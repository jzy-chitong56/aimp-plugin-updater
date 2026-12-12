#pragma once

#include <windows.h>
#include <functional>
#include <thread>

#include "Updater.h"

class SettingsDialog
{
public:
	explicit SettingsDialog(Updater& updater);
	~SettingsDialog();

	void ShowModal(HWND parentWindow);

private:
	void CreateControls();
	void Layout();
	void Refresh();
	void StartWorker(std::function<void()> task);
	void UpdateButtons();
	void OnUpdateSelected();
	void OnInstall();
	void OnOpenCache();
	void OnClearCache();
	void PumpMessages();
	void UpdateTexts();
	void OnLanguageChanged();

	int Scale(int value) const;
	static LRESULT CALLBACK WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
	static void RegisterWindowClass();

	Updater& updater;
	HWND parent = nullptr;
	HWND window = nullptr;
	HWND list = nullptr;
	HWND progress = nullptr;
	HWND summary = nullptr;
	HWND status = nullptr;
	HWND checkButton = nullptr;
	HWND updateButton = nullptr;
	HWND installButton = nullptr;
	HWND folderButton = nullptr;
	HWND cacheButton = nullptr;
	HWND clearButton = nullptr;
	HWND closeButton = nullptr;
	HWND autoCheckBox = nullptr;
	HWND autoDownloadBox = nullptr;
	HWND autoInstallBox = nullptr;
	HWND langLabel = nullptr;
	HWND langCombo = nullptr;

	std::thread worker;
	bool closing = false;
	int dpi = 96;
};
