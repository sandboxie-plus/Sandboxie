#pragma once

//
// One source tree, several products. The build says which one it makes; when it
// says nothing it is Sandboxie-Plus for Windows.
//
//   PRODUCT_WINEBOXIE		Wineboxie, for Linux
//
// Asked for with the product: the backend, the branding, the files built. What
// depends on the system is asked with _WIN32, and what a box can do with
// theAPI->GetTarget(). See Docs/MERGE_PLAN.md.
//

#if !defined(_WIN32) && !defined(RC_INVOKED) && !defined(PRODUCT_WINEBOXIE)
#error "Which product? Without a define it is Sandboxie-Plus, which is for Windows"
#endif

#ifdef PRODUCT_WINEBOXIE

// The Linux products have their own version and names
#include "../SandboxieLinux/version.h"

#else

#define VERSION_MJR		1
#define VERSION_MIN 	20
#define VERSION_REV 	0
#define VERSION_UPD 	0

#define INSIDER_BUILD

#ifndef STR
#define STR2(X) #X
#define STR(X) STR2(X)
#endif

#if VERSION_UPD > 0
  #define VERSION_BIN VERSION_MJR,VERSION_MIN,VERSION_REV,VERSION_UPD
  #define VERSION_STR STR(VERSION_MJR.VERSION_MIN.VERSION_REV.VERSION_UPD)
#else
  #define VERSION_BIN VERSION_MJR,VERSION_MIN,VERSION_REV
  #define VERSION_STR STR(VERSION_MJR.VERSION_MIN.VERSION_REV)
#endif

#define MY_PRODUCT_NAME_STRING  "Sandboxie-Plus"
#define MY_COMPANY_NAME_STRING  "sandboxie-plus.com"
#define MY_COPYRIGHT_STRING     "Copyright (C) 2020-2026 by David Xanatos (xanasoft.com)"

// The name in lower case, for folders and for entries in other programs' settings
#define MY_PRODUCT_ID			"sandboxie"

// How the product names itself to the update server ("software=")
#define MY_UPDATE_SOFTWARE		"sandboxie-plus"

// The programs
#define MY_MANAGER_NAME			"SandMan"
#define MY_MCP_NAME				"SbieMcp"
#define MY_MCP_FILE				MY_MCP_NAME ".exe"

#endif

// The update server is the same for all, it tells them apart by the name
#define MY_UPDATE_DOMAIN		"sandboxie-plus.com"
