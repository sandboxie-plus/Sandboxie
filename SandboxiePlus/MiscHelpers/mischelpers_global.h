#pragma once

//
// MiscHelpers used to be one library with one export macro. It is now
// CoreHelpers and GuiHelpers; this header keeps sources written against the
// old name compiling. New code includes the header of the half it means.
//
#include "corehelpers_global.h"
#include "guihelpers_global.h"

#define MISCHELPERS_EXPORT GUIHELPERS_EXPORT
