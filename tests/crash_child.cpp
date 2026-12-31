// Test tarafından SIGKILL ile öldürülen küçük indirici: crash_child VERITABANI KLASOR URL
#include <chrono>
#include <thread>

#include "engine.h"

int main(int, char** argv) {
  kepce::EngineOptions o;
  o.dbPath = argv[1];
  kepce::Engine engine(o);
  kepce::DownloadRequest r;
  r.dir = argv[2];
  r.url = argv[3];
  engine.add(r);
  while (true) std::this_thread::sleep_for(std::chrono::seconds(1));
}
