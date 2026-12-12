#include <cstdio>
#include <cstdlib>

#include <rex/app/title_app.h>
#include "generated/default/nfs_the_run_init.h"

extern "C" __attribute__((visibility("default"))) int SDL_main(int argc, char** argv) {
  if (const char* path = std::getenv("NFS_ANDROID_TRACE"); path && *path) {
    std::freopen(path, "w", stderr);
  }
  return rex::app::detail::RunGuarded([&] {
    rex::app::TitleApp app("nfs_the_run", kPPCImageConfig);
    if (app.Init(rex::CLIArgList::Parse(argc, argv)) && app.LaunchTitle()) {
      app.Run();
    }
    return app.Shutdown();
  });
}
