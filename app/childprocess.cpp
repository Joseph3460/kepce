#include "childprocess.h"

#ifdef _WIN32
#include <QVariant>
#include <windows.h>

namespace {
constexpr const char* kJob = "kepceIsNesnesi";
HANDLE jobOf(const QProcess& p) { return reinterpret_cast<HANDLE>(p.property(kJob).toULongLong()); }
}  // namespace

void childprocess::prepare(QProcess& p) {
  const HANDLE job = ::CreateJobObjectW(nullptr, nullptr);
  if (!job) return;
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
  limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  ::SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits);
  p.setProperty(kJob, static_cast<qulonglong>(reinterpret_cast<uintptr_t>(job)));
  QObject::connect(&p, &QObject::destroyed, [job] { ::CloseHandle(job); });
}

void childprocess::started(QProcess& p) {
  const HANDLE job = jobOf(p);
  if (!job) return;
  if (const HANDLE child = ::OpenProcess(PROCESS_SET_QUOTA | PROCESS_TERMINATE, FALSE, static_cast<DWORD>(p.processId()))) {
    ::AssignProcessToJobObject(job, child);
    ::CloseHandle(child);
  }
}

void childprocess::stop(QProcess& p) {
  if (const HANDLE job = jobOf(p)) ::TerminateJobObject(job, 1);
  p.kill();
  p.waitForFinished(2000);
}
#else
#include <csignal>
#include <sys/prctl.h>
#include <unistd.h>

void childprocess::prepare(QProcess& p) {
  p.setChildProcessModifier([] {
    ::setsid();
    ::prctl(PR_SET_PDEATHSIG, SIGTERM);
  });
}

void childprocess::started(QProcess&) {}

void childprocess::stop(QProcess& p) {
  if (p.processId() > 0) ::kill(static_cast<pid_t>(-p.processId()), SIGTERM);
  if (p.waitForFinished(1000)) return;
  if (p.processId() > 0) ::kill(static_cast<pid_t>(-p.processId()), SIGKILL);
  p.waitForFinished(1000);
}
#endif
