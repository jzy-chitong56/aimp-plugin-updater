#pragma once

#include <windows.h>
#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "Catalog.h"
#include "Config.h"
#include "PluginScanner.h"
#include "Version.h"

enum class ItemStatus
{
	NotMatched,      // 没有找到对应的在线记录
	UpToDate,        // 已是最新
	UpdateAvailable, // 有新版本
	Downloading,     // 正在下载
	Downloaded,      // 已下载，等待交给 AIMP 安装
	Ignored,         // 在忽略名单里，不检查
	Unknown,         // 无法判断版本
	Failed           // 出错
};

struct UpdateItem
{
	LocalPlugin local;
	CatalogEntry catalog;
	bool matched = false;
	bool isSelf = false;      // 更新器自身
	bool downloadable = false; // 允许下载/手动更新
	ItemStatus status = ItemStatus::NotMatched;
	std::wstring latestVersionText;
	std::wstring statusText;
	std::wstring error;
	int percent = 0;
	std::wstring packagePath; // 下载好的 .aimppack
};

struct UpdateState
{
	std::wstring phase;
	std::wstring detail;
	std::wstring lastCheck;
	int percent = 0;
	bool busy = false;
	int failed = 0;
};

const UINT kUpdaterNotifyMessage = WM_APP + 0x51;

class Updater
{
public:
	void Initialize(const std::wstring& profileDir, const std::vector<std::wstring>& pluginDirectories,
		const std::wstring& moduleDir, const std::wstring& modulePath,
		bool is64Bit, const std::wstring& selfFolder);
	void SetNotifyWindow(HWND window) { notifyWindow = window; }

	// 检查 + 自动静默下载，必须放到工作线程执行
	bool Check();
	void Cancel() { cancelFlag = true; }

	// 手动更新单个插件，必须放到工作线程执行
	bool DownloadOne(const std::wstring& folder);

	// 把已下载的包逐个交回 AIMP 官方安装程序（不重启）。
	// pump 用于等待期间抽出消息，保持窗口响应；工作线程里传空即可。
	bool InstallDownloaded(std::wstring& error, const std::function<void()>& pump = {});
	// 更新器自身：延迟模式会等当前窗口关闭后再交给 AIMP，避免卸载正在执行的 DLL
	bool InstallSelf(bool delayed, std::wstring& error);
	bool HasSelfUpdate() const;

	void Snapshot(std::vector<UpdateItem>& items, UpdateState& state) const;
	int DownloadedCount() const;
	const std::wstring& PluginsDir() const { return pluginsDir; }
	const std::vector<std::wstring>& PluginDirectories() const { return pluginDirectories; }
	const std::wstring& CacheDir() const { return cacheDir; }
	// 忽略名单（本地持久化到 updater.ini 的 [ignore]）
	bool IsIgnored(const std::wstring& folder) const;
	void SetIgnored(const std::wstring& folder, bool ignored);
	// 删除下载目录里所有安装包，返回删除数量
	int ClearCache();
	// 语言切换后重算列表文案（不联网）
	void RefreshTexts();
	Config& GetConfig() { return config; }
	bool Is64Bit() const { return is64; }
	const std::wstring& SelfManifestUrl() const { return selfManifestUrl; }
	void SetSelfManifestUrl(const std::wstring& url);

private:
	bool FetchCatalog();
	bool EvaluateItems(bool allowNetwork);
	bool DownloadItem(UpdateItem& item);
	bool CheckSelfUpdate();
	bool InstallPackage(const std::wstring& packagePath, std::wstring& error);
	std::wstring PluginsSignature() const;
	bool WaitForInstallChange(const std::wstring& before, int timeoutMs,
		const std::function<void()>& pump);
	void SetPhase(const std::wstring& phase, const std::wstring& detail, int percent);
	void Notify();

	std::wstring profileDir;
	std::wstring pluginsDir;
	std::vector<std::wstring> pluginDirectories;
	std::wstring cacheDir;
	std::wstring moduleDir;
	std::wstring modulePath;
	std::wstring selfFolder;
	std::wstring selfVersionText;
	std::wstring selfManifestUrl;
	std::wstring selfDownloadUrl;
	Version selfVersion;
	Version selfLatestVersion;
	bool is64 = false;

	Config config;
	mutable std::mutex mutex;
	std::vector<UpdateItem> items;
	UpdateState state;
	std::vector<CatalogEntry> catalog;

	std::atomic<bool> cancelFlag{false};
	std::atomic<HWND> notifyWindow{nullptr};
};
