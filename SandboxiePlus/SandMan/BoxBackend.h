#pragma once

//
// Which backend this program's Plus layer sits on.
//
// The Plus classes are one set of sources for every program. CSandBoxPlus
// and CSbieProcess derive from classes of QBoxBase and need no choice. The
// API object is different: CSbiePlusAPI has to be the backend's API class
// with the Plus additions on top, so its base is a name that means
// the class of the product's backend, see ../version.h for the products.
//

#ifndef PRODUCT_WINEBOXIE
#include "../QSbieAPI/SbieAPI.h"
#include "../QSbieAPI/Sandboxie/SbieTemplates.h"
typedef CSbieAPI CBackendAPI;
#else
#include "../QWineAPI/WineAPI.h"
typedef CWineAPI CBackendAPI;
#endif
