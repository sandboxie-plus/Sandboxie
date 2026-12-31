#pragma once

#include "../QBoxBase/SbieStatus.h"

//
// What the Plus layer needs from the program it is part of. The program's
// main object implements this and sets theHost; in SandMan that is CSandMan.
//
class CBoxPlusHost
{
public:
	virtual ~CBoxPlusHost() {}

	// Whether network rules are enforced by the system's filtering platform
	// (Sandboxie: WFP). Decides how "block internet access" is written.
	virtual bool	IsWFPEnabled() const = 0;

	// Show what went wrong with these operations, if anything did.
	virtual void	CheckResults(const QList<SB_STATUS>& Results, bool bAsync = false) = 0;

	// A line for the program's message log.
	virtual void	OnLogMessage(const QString& Message, bool bNotify = false) = 0;
};

extern CBoxPlusHost* theHost;

// The program's settings and its API object, which the Plus layer has always
// reached through these names.
extern class CSettings* theConf;
extern class CSbiePlusAPI* theAPI;
