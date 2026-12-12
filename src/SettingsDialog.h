#pragma once

#include <windows.h>
#include <functional>
#include <set>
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
	std::vector<std::wstring> CheckedUpdatableFolders();
	void OnUpdateSelected();
	void OnInstall();
	void OnCheck();
	void ShowReport();
	void OnIgnoreSelected(const std::wstring& folder, bool ignore);
	void OnOpenCache();
	void OnClearCache();
	void PumpMessages();
	void UpdateTexts();
	void OnLanguageChanged();

	int Scale(int value) const;
	int MeasureText(HWND control, const std::wstring& text) const;
	int ControlWidth(HWND control, int minimum, int padding) const;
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
	std::set<std::wstring> excluded;   // 被用户取消勾选的插件
	bool suppressCheckEvents = false;

	std::thread worker;
	bool closing = false;
	int dpi = 96;
};
