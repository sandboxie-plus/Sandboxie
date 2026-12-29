#pragma once

//
// Sandboxie-Plus's part of the Support library (..\Support, the same files
// in each Xanasoft tool): the certificate's types, as the driver defines them.
// The rest of the product (texts, where the certificate is kept, how UpdUtil
// runs elevated) is in SbieSupport.h.
//

#ifdef _WIN32
#include "../../Sandboxie/core/drv/verify.h"
#else
#include "../QBoxBase/BoxCert.h" // the same, for the other backends
#endif

#define EVAL_DAYS 10

// the program's settings
extern class CSettings* theConf;
