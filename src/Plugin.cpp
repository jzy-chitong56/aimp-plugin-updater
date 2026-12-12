#include <windows.h>

#include <atomic>
#include <string>
#include <thread>

#include "apiCore.h"
#include "apiPlugin.h"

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
			return const_cast<TChar*>(L"AIMP 插件更新器");
		case AIMP_PLUGIN_INFO_AUTHOR:
			return const_cast<TChar*>(L"Plugin Updater");
		case AIMP_PLUGIN_INFO_SHORT_DESCRIPTION:
			return const_cast<TChar*>(L"自动检查并安装 aimp.ru 插件目录中的新版本");
		case AIMP_PLUGIN_INFO_FULL_DESCRIPTION:
			return const_cast<TChar*>(
				L"读取本地已安装的插件版本，与 aimp.ru 插件目录比对，有新版本时静默下载，"
				L"再交给 AIMP 官方安装程序完成安装（无需重启）。也可通过清单检查更新器自身。");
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

		selfFolder = BaseName(g_moduleDir);
		if (_wcsicmp(selfFolder.c_str(), L"x64") == 0)
			selfFolder = BaseName(DirName(g_moduleDir));

		wchar_t moduleFile[MAX_PATH] = {};
		GetModuleFileNameW(g_instance, moduleFile, _countof(moduleFile));

		updater.Initialize(profileDir, pluginsDir, g_moduleDir, moduleFile, sizeof(void*) == 8, selfFolder);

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
