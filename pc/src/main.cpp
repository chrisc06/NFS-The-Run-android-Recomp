// nfs_the_run - ReXGlue Recompiled Project

#include <rex/app/title_app.h>

#include "generated/default/nfs_the_run_init.h"

class NfsTheRunApp : public rex::app::TitleApp {
 public:
  NfsTheRunApp() : TitleApp("nfs_the_run", kPPCImageConfig) {}
};

REX_TITLE_APP(NfsTheRunApp)
