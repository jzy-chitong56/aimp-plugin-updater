#include <windows.h>

#include <atomic>
#include <string>
#include <thread>
#include <vector>

#include "apiCore.h"
#include "apiMUI.h"
#include "apiPlugin.h"

#include "Lang.h"
#include "SettingsDialog.h"
#include "Updater.h"
#include "Util.h"

namespace
{
	HINSTANCE g_instance = nullptr;
	std::wstring g_moduleDir;

	std::wstring GetCorePath(IAIMPCore* core, int pathId)
	{
		std::wstring result;
		IAIMPString* value = nullptr;
		if (core && SUCCEEDED(core->GetPath(pathId, &value)) && value) {
			if (value->GetData())
				result = value->GetData();
			value->Release();
		}
		return result;
	}

	// AIMP 当前的界面语言名（如 "简体中文" / "English" / "Русский"）
	std::wstring GetAimpLanguageName(IAIMPCore* core)
	{
		std::wstring result;
		IAIMPServiceMUI* mui = nullptr;
		if (core && SUCCEEDED(core->QueryInterface(IID_IAIMPServiceMUI, (void**)&mui)) && mui) {
			IAIMPString* name = nullptr;
			if (SUCCEEDED(mui->GetName(&name)) && name) {
				if (name->GetData())
					result = name->GetData();
				name->Release();
			}
			mui->Release();
		}
		return result;
	}
}

class AimpPlugin : public IAIMPPlugin, public IAIMPExternalSettingsDialog
{
public:
	AimpPlugin()
		: refCount(1)
	{
	}

	// IUnknown
	HRESULT WINAPI QueryInterface(REFIID riid, void** obj) override
	{
		if (!obj)
			return E_POINTER;

		if (IsEqualIID(riid, IID_IUnknown)) {
			*obj = static_cast<IAIMPPlugin*>(this);
			AddRef();
			return S_OK;
		}
		if (IsEqualIID(riid, IID_IAIMPExternalSettingsDialog)) {
			*obj = static_cast<IAIMPExternalSettingsDialog*>(this);
			AddRef();
			return S_OK;
		}

		*obj = nullptr;
		return E_NOINTERFACE;
	}

	ULONG WINAPI AddRef() override
	{
		return ++refCount;
	}

	ULONG WINAPI Release() override
	{
		ULONG value = --refCount;
		if (value == 0)
			delete this;
		return value;
	}

	// IAIMPPlugin
	TChar* WINAPI InfoGet(int index) override
	{
		switch (index) {
		case AIMP_PLUGIN_INFO_NAME:
			return const_cast<TChar*>(L"AIMP Plugin Updater");
		case AIMP_PLUGIN_INFO_AUTHOR:
			return const_cast<TChar*>(L"Plugin Updater");
		case AIMP_PLUGIN_INFO_SHORT_DESCRIPTION:
			return const_cast<TChar*>(Tr(TextId::PluginShortDesc));
		case AIMP_PLUGIN_INFO_FULL_DESCRIPTION:
			return const_cast<TChar*>(Tr(TextId::PluginFullDesc));
		default:
			return nullptr;
		}
	}

	LongWord WINAPI InfoGetCategories() override
	{
		return AIMP_PLUGIN_CATEGORY_ADDONS;
	}

	HRESULT WINAPI Initialize(IAIMPCore* core) override
	{
		this->core = core;
		if (this->core)
			this->core->AddRef();

		std::wstring pluginsDir = GetCorePath(core, AIMP_CORE_PATH_PLUGINS);
		std::wstring profileDir = GetCorePath(core, AIMP_CORE_PATH_PROFILE);
		if (pluginsDir.empty() || profileDir.empty())
			return E_FAIL;

		std::vector<std::wstring> pluginDirectories;
		auto addPluginDirectory = [&](const std::wstring& path) {
			const std::wstring normalized = StripTrailingSlashes(path);
			if (normalized.empty())
				return;
			for (const std::wstring& existing : pluginDirectories) {
				if (_wcsicmp(existing.c_str(), normalized.c_str()) == 0)
					return;
			}
			pluginDirectories.push_back(normalized);
		};

		addPluginDirectory(pluginsDir);
		addPluginDirectory(JoinPath(profileDir, L"Plugins"));

		wchar_t aimpExe[MAX_PATH] = {};
		GetModuleFileNameW(nullptr, aimpExe, _countof(aimpExe));
		addPluginDirectory(JoinPath(DirName(aimpExe), L"Plugins"));

		// 某些安装方式下进程路径会指向启动器；AIMP 的 Langs 目录也能反推出安装根目录。
		const std::wstring langsDir = GetCorePath(core, AIMP_CORE_PATH_LANGS);
		if (!langsDir.empty())
			addPluginDirectory(JoinPath(DirName(langsDir), L"Plugins"));

		std::wstring modulePlugins = DirName(g_moduleDir);
		if (_wcsicmp(BaseName(g_moduleDir).c_str(), L"x64") == 0)
			modulePlugins = DirName(modulePlugins);
		if (_wcsicmp(BaseName(modulePlugins).c_str(), L"Plugins") == 0)
			addPluginDirectory(modulePlugins);

		selfFolder = BaseName(g_moduleDir);
		if (_wcsicmp(selfFolder.c_str(), L"x64") == 0)
			selfFolder = BaseName(DirName(g_moduleDir));

		wchar_t moduleFile[MAX_PATH] = {};
		GetModuleFileNameW(g_instance, moduleFile, _countof(moduleFile));

		updater.Initialize(profileDir, pluginDirectories, g_moduleDir, moduleFile, sizeof(void*) == 8, selfFolder);

		InitLanguage(updater.GetConfig().GetString(L"general", L"Language", L"auto"),
			GetAimpLanguageName(core));
		updater.RefreshTexts();

		if (updater.GetConfig().GetBool(L"general", L"AutoCheck", true)) {
			autoCheckThread = std::thread([this]() {
				Sleep(5000);
				updater.Check();
			});
		}

		return S_OK;
	}

	HRESULT WINAPI Finalize() override
	{
		updater.Cancel();
		if (autoCheckThread.joinable())
			autoCheckThread.join();

		if (core) {
			core->Release();
			core = nullptr;
		}
		return S_OK;
	}

	void WINAPI SystemNotification(int, IUnknown*) override
	{
	}

	// IAIMPExternalSettingsDialog
	void WINAPI Show(HWND parentWindow) override
	{
		SettingsDialog dialog(updater);
		dialog.ShowModal(parentWindow);
	}

private:
	virtual ~AimpPlugin()
	{
		updater.Cancel();
		if (autoCheckThread.joinable())
			autoCheckThread.join();
		if (core) {
			core->Release();
			core = nullptr;
		}
	}

	std::atomic<ULONG> refCount;
	IAIMPCore* core = nullptr;
	std::wstring selfFolder;
	Updater updater;
	std::thread autoCheckThread;
};

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID)
{
	if (reason == DLL_PROCESS_ATTACH) {
		g_instance = instance;
		DisableThreadLibraryCalls(instance);

		wchar_t path[MAX_PATH] = {};
		GetModuleFileNameW(instance, path, _countof(path));
		g_moduleDir = DirName(path);
	}
	return TRUE;
}

extern "C" HRESULT WINAPI AIMPPluginGetHeader(IAIMPPlugin** header)
{
	if (!header)
		return E_POINTER;

	*header = new AimpPlugin();
	return S_OK;
}
