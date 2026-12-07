#include "PCH.h"

#include "BlackFlash.h"
#include "Settings.h"

namespace
{
	void OnMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		switch (a_msg->type) {
		case SKSE::MessagingInterface::kInputLoaded:
			BlackFlash::RegisterInputSink();
			break;
		case SKSE::MessagingInterface::kDataLoaded:
			BlackFlash::OnDataLoaded();
			break;
		case SKSE::MessagingInterface::kPreLoadGame:
		case SKSE::MessagingInterface::kPostLoadGame:
		case SKSE::MessagingInterface::kNewGame:
			BlackFlash::OnLoadGame();
			break;
		case SKSE::MessagingInterface::kSaveGame:
			BlackFlash::OnSaveGame();
			break;
		default:
			break;
		}
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);

	Settings::Get().Load();

	if (!BlackFlash::InstallHooks()) {
		return false;
	}

	auto messaging = SKSE::GetMessagingInterface();
	if (!messaging || !messaging->RegisterListener(OnMessage)) {
		logger::error("Failed to register the SKSE messaging listener");
		return false;
	}

	logger::info("Black Flash loaded");
	return true;
}
