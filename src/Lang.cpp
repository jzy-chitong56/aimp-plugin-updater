#include "Lang.h"

#include <windows.h>

#include <algorithm>

namespace
{
	struct Entry
	{
		TextId id;
		const wchar_t* zh;
		const wchar_t* en;
	};

	// 只有这两张表需要维护，其他代码一律用 TextId
	const Entry kTexts[] = {
		{ TextId::AppTitle, L"AIMP 插件更新器", L"AIMP Plugin Updater" },

		{ TextId::ColPlugin, L"插件", L"Plugin" },
		{ TextId::ColLocal, L"本地版本", L"Local" },
		{ TextId::ColLatest, L"最新版本", L"Latest" },
		{ TextId::ColStatus, L"状态", L"Status" },

		{ TextId::BtnCheck, L"检查更新", L"Check for updates" },
		{ TextId::BtnUpdateSelected, L"更新所选", L"Update selected" },
		{ TextId::BtnInstall, L"安装已下载", L"Install downloaded" },
		{ TextId::BtnOpenFolder, L"打开插件目录", L"Open plugin folder" },
		{ TextId::BtnOpenCache, L"打开下载目录", L"Open download folder" },
		{ TextId::BtnClearCache, L"清理下载", L"Clear downloads" },
		{ TextId::BtnClose, L"关闭", L"Close" },

		{ TextId::ChkAutoCheck, L"启动时自动检查", L"Check on startup" },
		{ TextId::ChkAutoDownload, L"自动下载新版本", L"Auto-download updates" },
		{ TextId::ChkAutoInstall, L"自动安装（调 AIMP 安装）", L"Auto-install (via AIMP)" },

		{ TextId::LangLabel, L"语言", L"Language" },
		{ TextId::LangAuto, L"跟随 AIMP", L"Follow AIMP" },
		{ TextId::LangZh, L"简体中文", L"简体中文" },
		{ TextId::LangEn, L"English", L"English" },

		{ TextId::SummaryInstalled, L"已安装 {0} 个插件", L"{0} plugin(s) installed" },
		{ TextId::SummaryUpdatable, L"{0} 个有新版本", L"{0} update(s) available" },
		{ TextId::SummaryDownloaded, L"{0} 个已下载待安装", L"{0} downloaded, pending install" },
		{ TextId::SummaryLastCheck, L"上次检查 {0}", L"last check {0}" },

		{ TextId::PhaseReady, L"就绪", L"Ready" },
		{ TextId::PhaseChecking, L"正在检查更新", L"Checking for updates" },
		{ TextId::PhaseCanceled, L"已取消", L"Canceled" },
		{ TextId::PhaseFetchingCatalog, L"正在读取在线插件目录", L"Reading online catalog" },
		{ TextId::PhasePageOf, L"第 {0} 页", L"page {0}" },
		{ TextId::PhaseEmptyCatalog, L"在线目录为空", L"Online catalog is empty" },
		{ TextId::PhaseEtagCompare, L"正在比对文件指纹", L"Comparing file fingerprints" },
		{ TextId::PhaseSelfCheck, L"正在检查更新器自身", L"Checking the updater itself" },
		{ TextId::PhaseDownloading, L"正在下载 {0}", L"Downloading {0}" },
		{ TextId::PhaseInstallHandoff, L"交给 AIMP 安装（{0}）", L"Handing to AIMP ({0})" },
		{ TextId::PhaseInstallWaiting, L"等待 AIMP 完成安装（{0}）", L"Waiting for AIMP to install ({0})" },
		{ TextId::PhaseInstallWaitHint, L"{0} · 若 AIMP 弹确认框请点安装",
			L"{0} · confirm the AIMP prompt to install" },
		{ TextId::PhaseInstallDone, L"安装完成，已重新读取本地版本",
			L"Install finished, local versions reloaded" },
		{ TextId::PhaseInstallIncomplete, L"安装未全部完成", L"Install not fully completed" },
		{ TextId::PhaseChecked, L"检查完成", L"Check finished" },
		{ TextId::PhaseCheckFailed, L"检查失败", L"Check failed" },
		{ TextId::PhaseDownloaded, L"已下载，可以安装", L"Downloaded, ready to install" },
		{ TextId::PhaseDownloadFailed, L"下载失败", L"Download failed" },
		{ TextId::PhaseSelfScheduled, L"更新器将在窗口关闭后自行安装",
			L"The updater will install itself after this window closes" },
		{ TextId::PhaseSelfScheduledHint, L"已安排安装，本窗口关闭后由 AIMP 完成",
			L"Scheduled; AIMP will finish once this window closes" },

		{ TextId::StNotInCatalog, L"目录中没有对应记录", L"Not found in catalog" },
		{ TextId::StNo32, L"该插件不支持 32 位 AIMP", L"No 32-bit build for this plugin" },
		{ TextId::StNo64, L"该插件不支持 64 位 AIMP", L"No 64-bit build for this plugin" },
		{ TextId::StUpdateTo, L"可更新 {0} → {1}", L"Update {0} → {1}" },
		{ TextId::StUpToDate, L"已是最新", L"Up to date" },
		{ TextId::StUpToDateNewer, L"已是最新（本地版本更高）", L"Up to date (local is newer)" },
		{ TextId::StLocalUnknown, L"本地版本未知，可手动更新",
			L"Local version unknown, update manually" },
		{ TextId::StNoCatalogVersion, L"目录无版本号，首次比对需要先更新一次",
			L"No version in catalog; update once to set a baseline" },
		{ TextId::StClickToCompare, L"点击“检查更新”比对文件指纹",
			L"Click “Check for updates” to compare fingerprints" },
		{ TextId::StFileChanged, L"可更新（文件已变化）", L"Update available (file changed)" },
		{ TextId::StNoOnlineInfo, L"无法获取在线文件信息", L"Cannot read online file info" },
		{ TextId::StDownloaded, L"已下载，点击“安装已下载”",
			L"Downloaded; click “Install downloaded”" },
		{ TextId::StDownloading, L"正在下载…", L"Downloading…" },
		{ TextId::StCanceled, L"已取消", L"Canceled" },
		{ TextId::StDownloadFailed, L"下载失败：{0}", L"Download failed: {0}" },
		{ TextId::StInstalledByAimp, L"已由 AIMP 安装", L"Installed by AIMP" },
		{ TextId::StIgnored, L"已在忽略名单，不再检查", L"Ignored, no longer checked" },

		{ TextId::SelfName, L"AIMP 插件更新器（自身）", L"AIMP Plugin Updater (itself)" },
		{ TextId::SelfNoSource, L"未配置自身更新源（见 updater.ini）",
			L"No self-update source configured (see updater.ini)" },
		{ TextId::SelfNotChecked, L"尚未检查自身更新", L"Self-update not checked yet" },

		{ TextId::MsgNoDownloadPending, L"没有已下载的更新。先点“检查更新”下载。",
			L"Nothing downloaded yet. Click “Check for updates” first." },
		{ TextId::MsgSelectPlugin, L"请先勾选要更新的插件。",
			L"Check at least one plugin to update." },
		{ TextId::ConfirmInstall,
			L"将把 {0} 个安装包逐个交给 AIMP 官方安装程序，不需要重启。\n\n"
			L"每次交一个，等 AIMP 装完（插件目录发生变化）再交下一个。继续吗？",
			L"{0} package(s) will be handed to AIMP's official installer one by one; no restart needed.\n\n"
			L"Each one waits until the plugin folder changes before the next. Continue?" },
		{ TextId::MsgSelfWillClose,
			L"其余更新已交给 AIMP。\n更新器自身需要在本窗口关闭后安装，窗口即将关闭。",
			L"Other updates were handed to AIMP.\nThe updater itself must be installed after this window "
			L"closes; closing now." },
		{ TextId::MsgNoCheckedUpdate,
			L"勾选的插件当前没有可下载的更新。请先检查更新，并选择状态为“可更新”或“版本未知”的插件。",
			L"The checked plugins have no downloadable update. Check for updates first and select "
			L"plugins marked as update available or unknown version." },
		{ TextId::ConfirmClearCache, L"将删除下载目录里的全部安装包，已安装的插件不受影响。继续？",
			L"Delete all downloaded packages? Installed plugins are not affected." },
		{ TextId::MsgCacheEmpty, L"下载目录里没有安装包。", L"No downloaded packages." },
		{ TextId::MsgCacheCleared, L"已删除 {0} 个安装包。", L"Deleted {0} package(s)." },
		{ TextId::ConfirmCloseWhileBusy, L"正在检查或下载更新，确定要停止并关闭吗？",
			L"Updates are being checked or downloaded. Stop and close?" },

		{ TextId::ErrNoDownloadUrl, L"没有可用的下载地址", L"No download URL available" },
		{ TextId::ErrInstallTimeout,
			L"“{0}” 在 60 秒内没有安装完成，后面的包没有继续交给 AIMP",
			L"“{0}” did not finish installing within 60 seconds; remaining packages were not handed over" },
		{ TextId::ErrInstallCanceled, L"安装被取消", L"Install canceled" },
		{ TextId::ErrPackageMissing, L"安装包不存在: {0}", L"Package not found: {0}" },
		{ TextId::ErrHandoffFailed, L"无法把安装包交给 AIMP（错误码 {0}）",
			L"Cannot hand the package to AIMP (error {0})" },
		{ TextId::ErrNoSelfPackage, L"没有已下载的更新器更新包",
			L"No downloaded updater package" },
		{ TextId::ErrSelfLaunchFailed, L"无法启动自身更新（错误码 {0}）",
			L"Cannot start self-update (error {0})" },
		{ TextId::ErrNothingDownloaded, L"没有已下载的更新", L"Nothing downloaded yet" },

		{ TextId::MenuIgnore, L"不再检查此插件", L"Ignore this plugin" },
		{ TextId::MenuOpenRelease, L"打开发布页", L"Open release page" },
		{ TextId::MenuRestore, L"恢复检查", L"Resume checking" },

		{ TextId::ReportChecked, L"检查完成，共 {0} 个插件", L"Check finished, {0} plugin(s) in total" },
		{ TextId::ReportUpdatable, L"· 可更新 {0} 个", L"· {0} update(s) available" },
		{ TextId::ReportDownloaded, L"· 已下载 {0} 个", L"· {0} downloaded" },
		{ TextId::ReportLatest, L"· 已是最新 {0} 个", L"· {0} up to date" },
		{ TextId::ReportNotInCatalog, L"· 目录中未找到 {0} 个（已自动忽略）", L"· {0} not found in catalog (ignored automatically)" },
		{ TextId::ReportIgnored, L"· 忽略名单 {0} 个", L"· {0} ignored by you" },
		{ TextId::ReportFailed, L"· 下载/安装失败 {0} 个：{1}", L"· {0} download/install failure(s): {1}" },
		{ TextId::ReportUnknown, L"· 版本无法判断 {0} 个", L"· {0} with unknown version" },
		{ TextId::ReportScanDirs, L"实际扫描目录：\n{0}", L"Folders actually scanned:\n{0}" },
		{ TextId::ReportHint, L"右键可打开发布页或把插件加入忽略名单。",
			L"Right-click to open a release page or ignore a plugin." },

		{ TextId::PluginShortDesc, L"自动检查并安装 aimp.ru 插件目录中的新版本",
			L"Checks the aimp.ru catalog and installs plugin updates" },
		{ TextId::PluginFullDesc,
			L"读取本地已安装的插件版本，与 aimp.ru 插件目录比对，有新版本时静默下载，"
			L"再交给 AIMP 官方安装程序完成安装（无需重启）。也可通过清单检查更新器自身。",
			L"Reads local plugin versions, compares them with the aimp.ru catalog, downloads updates "
			L"silently and hands them to AIMP's official installer (no restart). The updater can also "
			L"update itself via a manifest." },
	};

	std::wstring g_setting = L"auto";
	std::wstring g_aimpLanguageName;
	bool g_chinese = true;

	const Entry* Find(TextId id)
	{
		for (const Entry& entry : kTexts) {
			if (entry.id == id)
				return &entry;
		}
		return nullptr;
	}

	std::wstring Lower(std::wstring text)
	{
		std::transform(text.begin(), text.end(), text.begin(), [](wchar_t c) { return towlower(c); });
		return text;
	}

	bool LooksChinese(const std::wstring& name)
	{
		if (name.empty())
			return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE;

		const std::wstring lower = Lower(name);
		if (lower.find(L"中文") != std::wstring::npos || lower.find(L"简体") != std::wstring::npos ||
			lower.find(L"chinese") != std::wstring::npos || lower.find(L"china") != std::wstring::npos)
			return true;

		// 语言包里可能直接写代码，如 "zh-CN" / "chs"
		return lower == L"zh" || lower == L"chs" || lower == L"zh-cn" || lower == L"zh_cn";
	}
}

void InitLanguage(const std::wstring& setting, const std::wstring& aimpLanguageName)
{
	g_aimpLanguageName = aimpLanguageName;
	ApplyLanguageSetting(setting);
}

void ApplyLanguageSetting(const std::wstring& setting)
{
	if (setting == L"zh" || setting == L"en")
		g_setting = setting;
	else
		g_setting = L"auto";

	if (g_setting == L"zh")
		g_chinese = true;
	else if (g_setting == L"en")
		g_chinese = false;
	else
		g_chinese = LooksChinese(g_aimpLanguageName);
}

std::wstring CurrentLanguageSetting()
{
	return g_setting;
}

bool IsChinese()
{
	return g_chinese;
}

const wchar_t* Tr(TextId id)
{
	const Entry* entry = Find(id);
	if (!entry)
		return L"";
	return g_chinese ? entry->zh : entry->en;
}

std::wstring Format(TextId id, const std::vector<std::wstring>& args)
{
	std::wstring text = Tr(id);
	for (size_t i = 0; i < args.size(); ++i) {
		const std::wstring token = L"{" + std::to_wstring(i) + L"}";
		size_t position = 0;
		while ((position = text.find(token, position)) != std::wstring::npos) {
			text.replace(position, token.size(), args[i]);
			position += args[i].size();
		}
	}
	return text;
}
