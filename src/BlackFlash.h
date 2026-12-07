#pragma once

namespace BlackFlash
{
	bool InstallHooks();
	void RegisterInputSink();
	void OnDataLoaded();
	void OnSaveGame();
	void OnLoadGame();
}
