#pragma once

#include <QtCore/qglobal.h>

#ifndef BUILD_STATIC
# if defined(QBOXBASE_LIB)
#  define QBOXBASE_EXPORT Q_DECL_EXPORT
# else
#  define QBOXBASE_EXPORT Q_DECL_IMPORT
# endif
#else
# define QBOXBASE_EXPORT
#endif
