#pragma once
#include "Round/OTGGhost.h"

class SWidget;
namespace otg::ghost
{
	TSharedRef<SWidget> Controls(FOptions& Options, TFunction<void()> Refresh, bool bSetup);
}
