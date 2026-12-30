// Test tarafından SIGKILL ile öldürülen küçük indirici: crash_child VERITABANI KLASOR URL
#include <unistd.h>

#include "engine.h"

int main(int, char** argv) {
  kepce::EngineOptions o;
  o.dbPath = argv[1];
  kepce::Engine engine(o);
  kepce::DownloadRequest r;
  r.dir = argv[2];
  r.url = argv[3];
  engine.add(r);
  while (true) ::pause();
}
