#include "Updater.h"

#include "Http.h"
#include "Lang.h"
#include "Util.h"

#include <shellapi.h>

#include <algorithm>
#include <ctime>
#include <set>
#include <thread>

namespace
{
	const wchar_t* kSiteBase = L"https://aimp.ru";
	const int kPageSize = 20;
	const int kMaxPages = 40;
	const int kInstallTimeoutMs = 60 * 1000;
	const int kInstallPollMs = 250;

	std::wstring Today()
	{
		SYSTEMTIME time = {};
		GetLocalTime(&time);
		wchar_t buffer[32];
		swprintf(buffer, _countof(buffer), L"%04d-%02d-%02d %02d:%02d", time.wYear, time.wMonth, time.wDay,
			time.wHour, time.wMinute);
		return buffer;
	}

	std::wstring Compact(const std::wstring& text)
	{
		std::wstring result;
		for (wchar_t c : text) {
			if (iswalnum(c))
				result += (wchar_t)towlower(c);
		}
		return result;
	}

	std::vector<std::wstring> Tokens(const std::wstring& text)
	{
		static const wchar_t* stopWords[] = {
			L"aimp", L"plugin", L"plugins", L"for", L"the", L"addon", L"addons", L"extension", L"extensions"
		};

		std::vector<std::wstring> result;
		std::wstring current;
		for (wchar_t c : text) {
			if (iswalnum(c)) {
				current += (wchar_t)towlower(c);
			} else if (!current.empty()) {
				result.push_back(current);
				current.clear();
			}
		}
		if (!current.empty())
			result.push_back(current);

		result.erase(std::remove_if(result.begin(), result.end(), [&](const std::wstring& token) {
			if (token.size() < 2)
				return true;
			for (const wchar_t* stopWord : stopWords) {
				if (token == stopWord)
					return true;
			}
			return false;
		}), result.end());

		return result;
	}

	double MatchScore(const std::wstring& left, const std::wstring& right)
	{
		std::wstring a = Compact(left);
		std::wstring b = Compact(right);
		if (a.empty() || b.empty())
			return 0.0;
		if (a == b)
			return 1.0;
		if (a.size() >= 4 && b.size() >= 4 && (a.find(b) != std::wstring::npos || b.find(a) != std::wstring::npos))
			return 0.9;

		std::vector<std::wstring> leftTokens = Tokens(left);
		std::vector<std::wstring> rightTokens = Tokens(right);
		if (leftTokens.empty() || rightTokens.empty())
			return 0.0;

		std::set<std::wstring> leftSet(leftTokens.begin(), leftTokens.end());
		std::set<std::wstring> rightSet(rightTokens.begin(), rightTokens.end());

		size_t common = 0;
		for (const std::wstring& token : leftSet) {
			if (rightSet.count(token))
				++common;
		}
		size_t total = leftSet.size() + rightSet.size() - common;
		return total == 0 ? 0.0 : (double)common / (double)total;
	}

	// 自身更新清单，支持 "version=1.2.0 / url=https://..." 或 {"version":"1.2.0","url":"https://..."}
	void ParseSelfManifest(const std::wstring& text, Version& version, std::wstring& url)
	{
		auto valueOf = [&](const wchar_t* key) -> std::wstring {
			size_t position = text.find(key);
			if (position == std::wstring::npos)
				return std::wstring();
			position += wcslen(key);
			while (position < text.size() && (text[position] == L' ' || text[position] == L'\t' ||
				text[position] == L'"' || text[position] == L'\'' || text[position] == L'=' || text[position] == L':')) {
				++position;
			}
			std::wstring value;
			while (position < text.size()) {
				wchar_t c = text[position];
				if (c == L'\r' || c == L'\n' || c == L'"' || c == L',' || c == L'}')
					break;
				value += c;
				++position;
			}
			return Trim(value);
		};

		version = ParseVersionString(valueOf(L"version"));
		url = valueOf(L"url");
	}

	// 插件目录快照（路径/大小/修改时间），用来判断 AIMP 是否真的把包装进去了
	void CollectTreeSignature(const std::wstring& dir, const std::wstring& prefix,
		unsigned long long& hash, int& files)
	{
		WIN32_FIND_DATAW data = {};
		HANDLE find = FindFirstFileW(JoinPath(dir, L"*").c_str(), &data);
		if (find == INVALID_HANDLE_VALUE)
			return;

		do {
			if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0)
				continue;

			const std::wstring path = JoinPath(dir, data.cFileName);
			if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
				CollectTreeSignature(path, prefix + data.cFileName + L"/", hash, files);
				continue;
			}

			++files;
			hash = hash * 131 + std::hash<std::wstring>()(prefix + data.cFileName);
			hash = hash * 131 + data.nFileSizeLow;
			hash = hash * 131 + data.ftLastWriteTime.dwLowDateTime;
		} while (FindNextFileW(find, &data));
		FindClose(find);
	}

	std::wstring TreeSignature(const std::wstring& dir)
	{
		unsigned long long hash = 1469598103934665603ULL;
		int files = 0;
		CollectTreeSignature(dir, std::wstring(), hash, files);
		return std::to_wstring(hash) + L":" + std::to_wstring(files);
	}
}

void Updater::Initialize(const std::wstring& profile, const std::vector<std::wstring>& pluginDirs,
	const std::wstring& module, const std::wstring& moduleFile,
	bool is64Bit, const std::wstring& self)
{
	profileDir = JoinPath(profile, L"PluginUpdater");
	pluginsDir = pluginDirs.empty() ? std::wstring() : StripTrailingSlashes(pluginDirs.front());
	for (const std::wstring& dir : pluginDirs) {
		const std::wstring normalized = StripTrailingSlashes(dir);
		bool duplicate = false;
		for (const std::wstring& existing : pluginDirectories) {
			if (_wcsicmp(existing.c_str(), normalized.c_str()) == 0) {
				duplicate = true;
				break;
			}
		}
		if (!normalized.empty() && !duplicate)
			pluginDirectories.push_back(normalized);
	}
	cacheDir = JoinPath(profileDir, L"cache");
	moduleDir = module;
	modulePath = moduleFile;
	selfFolder = self;
	is64 = is64Bit;

	EnsureDir(profileDir);
	EnsureDir(cacheDir);

	// 旧版本用过的暂存目录（重启安装方案）已废弃
	DeleteTree(JoinPath(profileDir, L"pending"));
	// 旧版本缓存过目录和自身清单，现在每次都联网取，清掉残留
	DeleteFileW(JoinPath(cacheDir, L"catalog.txt").c_str());
	DeleteFileW(JoinPath(cacheDir, L"self.txt").c_str());

	config.SetPath(JoinPath(profileDir, L"updater.ini"));
	state.lastCheck = config.GetString(L"general", L"LastCheck", L"");
	selfManifestUrl = config.GetString(L"self", L"ManifestUrl", L"");

	ReadDllVersion(modulePath, selfVersion, selfVersionText);
	EvaluateItems(false);
}

void Updater::SetSelfManifestUrl(const std::wstring& url)
{
	selfManifestUrl = url;
	config.SetString(L"self", L"ManifestUrl", url);
}

void Updater::SetPhase(const std::wstring& phase, const std::wstring& detail, int percent)
{
	{
		std::lock_guard<std::mutex> lock(mutex);
		state.phase = phase;
		state.detail = detail;
		state.percent = percent;
	}
	Notify();
}

void Updater::Notify()
{
	HWND window = notifyWindow.load();
	if (window)
		PostMessageW(window, kUpdaterNotifyMessage, 0, 0);
}

void Updater::Snapshot(std::vector<UpdateItem>& outItems, UpdateState& outState) const
{
	std::lock_guard<std::mutex> lock(mutex);
	outItems = items;
	outState = state;
}

int Updater::DownloadedCount() const
{
	std::lock_guard<std::mutex> lock(mutex);
	int count = 0;
	for (const UpdateItem& item : items) {
		if (item.status == ItemStatus::Downloaded && !item.packagePath.empty())
			++count;
	}
	return count;
}

bool Updater::FetchCatalog()
{
	std::vector<CatalogEntry> fetched;
	std::set<int> seenIds;

	for (int page = 0; page < kMaxPages; ++page) {
		if (cancelFlag)
			return false;

		wchar_t url[512];
		swprintf(url, _countof(url), L"%s/?do=catalog&os=desktop&id=2&pagesize=%d&page=%d", kSiteBase, kPageSize, page);

		SetPhase(Tr(TextId::PhaseFetchingCatalog), Format(TextId::PhasePageOf, { std::to_wstring(page + 1) }),
			(std::min)(10 + page * 8, 55));

		std::string html;
		std::wstring error;
		HttpOptions options;
		options.cancel = &cancelFlag;
		if (!HttpGetText(url, html, error, options)) {
			if (fetched.empty()) {
				std::lock_guard<std::mutex> lock(mutex);
				state.failed++;
				state.detail = error;
				return false;
			}
			break;
		}

		std::vector<CatalogEntry> entries = ParseCatalogPage(html);
		if (entries.empty())
			break;

		for (const CatalogEntry& entry : entries) {
			if (seenIds.insert(entry.id).second)
				fetched.push_back(entry);
		}

		if ((int)entries.size() < kPageSize)
			break;
	}

	if (fetched.empty()) {
		std::lock_guard<std::mutex> lock(mutex);
		state.failed++;
		state.detail = Tr(TextId::PhaseEmptyCatalog);
		return false;
	}

	{
		std::lock_guard<std::mutex> lock(mutex);
		catalog = fetched;
	}

	return true;
}

bool Updater::EvaluateItems(bool allowNetwork)
{
	std::vector<LocalPlugin> locals = ScanInstalledPlugins(pluginDirectories);
	std::vector<UpdateItem> result;
	result.reserve(locals.size() + 1);

	std::vector<CatalogEntry> catalogCopy;
	{
		std::lock_guard<std::mutex> lock(mutex);
		catalogCopy = catalog;
	}

	for (const LocalPlugin& local : locals) {
		if (cancelFlag)
			return false;
		if (!selfFolder.empty() && _wcsicmp(local.folder.c_str(), selfFolder.c_str()) == 0)
			continue;

		UpdateItem item;
		item.local = local;

		const CatalogEntry* best = nullptr;
		std::wstring mapped = config.GetString(L"map", local.folder.c_str(), L"");
		if (!mapped.empty()) {
			int mappedId = _wtoi(mapped.c_str());
			for (const CatalogEntry& entry : catalogCopy) {
				if (entry.id == mappedId) {
					best = &entry;
					break;
				}
			}
		}

		if (!best) {
			double bestScore = 0.0;
			for (const CatalogEntry& entry : catalogCopy) {
				double score = (std::max)(MatchScore(local.displayName, entry.title),
					MatchScore(local.folder, entry.title));
				if (score > bestScore) {
					bestScore = score;
					best = &entry;
				}
			}
			if (bestScore < 0.5)
				best = nullptr;
		}

		if (best) {
			item.matched = true;
			item.catalog = *best;
			item.latestVersionText = best->version.valid ? best->version.ToString() : best->date;
		}

		if (!best) {
			item.status = ItemStatus::NotMatched;
			item.statusText = Tr(TextId::StNotInCatalog);
		} else if (!best->SupportsX86() && !is64) {
			item.status = ItemStatus::Failed;
			item.statusText = Tr(TextId::StNo32);
		} else if (is64 && !best->SupportsX64()) {
			item.status = ItemStatus::Failed;
			item.statusText = Tr(TextId::StNo64);
		} else {
			Version localVersion = local.version;
			if (!localVersion.valid) {
				std::wstring recorded = config.GetString(L"installed", local.folder.c_str(), L"");
				if (!recorded.empty())
					localVersion = ParseVersionString(recorded);
			}

			if (best->version.valid && localVersion.valid) {
				int compare = CompareVersions(best->version, localVersion);
				if (compare > 0) {
					item.status = ItemStatus::UpdateAvailable;
					item.statusText = Format(TextId::StUpdateTo, { localVersion.ToString(), best->version.ToString() });
				} else {
					item.status = ItemStatus::UpToDate;
					item.statusText = compare < 0 ? Tr(TextId::StUpToDateNewer) : Tr(TextId::StUpToDate);
				}
			} else if (best->version.valid && !localVersion.valid) {
				item.status = ItemStatus::Unknown;
				item.statusText = Tr(TextId::StLocalUnknown);
			} else {
				// 目录里没有版本号，只能比对下载文件的指纹
				std::wstring key = std::to_wstring(best->id);
				std::wstring stored = config.GetString(L"etag", key.c_str(), L"");
				if (stored.empty()) {
					item.status = ItemStatus::Unknown;
					item.statusText = Tr(TextId::StNoCatalogVersion);
				} else if (!allowNetwork || cancelFlag) {
					item.status = ItemStatus::Unknown;
					item.statusText = Tr(TextId::StClickToCompare);
				} else {
					SetPhase(Tr(TextId::PhaseEtagCompare), best->title, 60);

					std::wstring url = std::wstring(kSiteBase) + best->downloadPath;
					std::wstring error;
					HttpHeaders headers;
					HttpOptions options;
					options.cancel = &cancelFlag;
					if (HttpGetHeaders(url, headers, error, options) && !headers.etag.empty()) {
						if (_wcsicmp(headers.etag.c_str(), stored.c_str()) != 0) {
							item.status = ItemStatus::UpdateAvailable;
							item.statusText = Tr(TextId::StFileChanged);
						} else {
							item.status = ItemStatus::UpToDate;
							item.statusText = Tr(TextId::StUpToDate);
						}
					} else {
						item.status = ItemStatus::Unknown;
						item.statusText = Tr(TextId::StNoOnlineInfo);
					}
				}
			}
		}

		// 允许下载的条件：目录里有记录、位数兼容、且不是“已最新/未找到”
		if (best) {
			const bool archOk = is64 ? best->SupportsX64() : best->SupportsX86();
			item.downloadable = archOk && (item.status == ItemStatus::UpdateAvailable ||
				item.status == ItemStatus::Unknown || item.status == ItemStatus::Downloaded ||
				item.status == ItemStatus::Failed);
		}

		if (IsIgnored(local.folder)) {
			item.status = ItemStatus::Ignored;
			item.statusText = Tr(TextId::StIgnored);
			item.downloadable = false;
		}

		// 已有下载好的包（上次没安装）
		std::wstring package = JoinPath(cacheDir, std::to_wstring(item.catalog.id) + L".aimppack");
		if (item.matched && item.status == ItemStatus::UpdateAvailable && FileExists(package)) {
			item.status = ItemStatus::Downloaded;
			item.statusText = Tr(TextId::StDownloaded);
			item.packagePath = package;
			item.percent = 100;
		}

		result.push_back(item);
	}

	// 更新器自身
	UpdateItem self;
	self.isSelf = true;
	self.matched = true;
	self.local.folder = selfFolder;
	self.local.displayName = Tr(TextId::SelfName);
	self.local.version = selfVersion;
	self.local.versionText = selfVersionText.empty() ? L"?" : selfVersionText;
	self.catalog.title = L"AIMP Plugin Updater";
	if (selfLatestVersion.valid) {
		self.latestVersionText = selfLatestVersion.ToString();
		if (selfVersion.valid && CompareVersions(selfLatestVersion, selfVersion) > 0) {
			self.status = ItemStatus::UpdateAvailable;
			self.statusText = Format(TextId::StUpdateTo, { selfVersionText, selfLatestVersion.ToString() });
		} else {
			self.status = ItemStatus::UpToDate;
			self.statusText = Tr(TextId::StUpToDate);
		}
	} else {
		self.status = ItemStatus::Unknown;
		self.statusText = selfManifestUrl.empty() ? Tr(TextId::SelfNoSource) : Tr(TextId::SelfNotChecked);
	}

	self.downloadable = self.status == ItemStatus::UpdateAvailable && !selfDownloadUrl.empty();

	{
		std::wstring selfPackage = JoinPath(cacheDir, L"self.aimppack");
		if (self.status == ItemStatus::UpdateAvailable && FileExists(selfPackage)) {
			self.status = ItemStatus::Downloaded;
			self.statusText = Tr(TextId::StDownloaded);
			self.packagePath = selfPackage;
			self.percent = 100;
		}
	}

	result.push_back(self);

	{
		std::lock_guard<std::mutex> lock(mutex);
		items = result;
	}
	return true;
}

bool Updater::DownloadItem(UpdateItem& item)
{
	const std::wstring folder = item.local.folder;
	const bool self = item.isSelf;
	const std::wstring url = self ? selfDownloadUrl : (std::wstring(kSiteBase) + item.catalog.downloadPath);
	const std::wstring packageFile = self ? JoinPath(cacheDir, L"self.aimppack") :
		JoinPath(cacheDir, std::to_wstring(item.catalog.id) + L".aimppack");
	const std::wstring title = self ? Tr(TextId::AppTitle) : item.catalog.title;

	if (url.empty()) {
		std::lock_guard<std::mutex> lock(mutex);
		state.failed++;
		state.detail = Tr(TextId::ErrNoDownloadUrl);
		return false;
	}

	auto setStatus = [&](ItemStatus status, const std::wstring& text, int percent) {
		std::lock_guard<std::mutex> lock(mutex);
		for (UpdateItem& current : items) {
			if (current.isSelf == self && current.local.folder == folder) {
				current.status = status;
				current.statusText = text;
				current.percent = percent;
				if (status == ItemStatus::Downloaded)
					current.packagePath = packageFile;
				break;
			}
		}
	};

	SetPhase(Format(TextId::PhaseDownloading, { title }), L"", 0);
	setStatus(ItemStatus::Downloading, Tr(TextId::StDownloading), 0);

	HttpHeaders headers;
	std::wstring error;
	int lastPercent = -1;
	HttpOptions options;
	options.cancel = &cancelFlag;
	options.progress = [&](long long done, long long total) -> bool {
		int percent = total > 0 ? (int)(done * 100 / total) : 0;
		if (percent != lastPercent) {
			lastPercent = percent;
			{
				std::lock_guard<std::mutex> lock(mutex);
				state.percent = percent;
				state.detail = title + L" " + std::to_wstring(percent) + L"%";
				for (UpdateItem& current : items) {
					if (current.isSelf == self && current.local.folder == folder) {
						current.percent = percent;
						break;
					}
				}
			}
			Notify();
		}
		return !cancelFlag;
	};

	if (!HttpDownloadFile(url, packageFile, error, options, &headers)) {
		if (cancelFlag) {
			setStatus(ItemStatus::UpdateAvailable, Tr(TextId::StCanceled), 0);
		} else {
			setStatus(ItemStatus::Failed, Format(TextId::StDownloadFailed, { error }), 0);
			DeleteFileW(packageFile.c_str());
		}
		return false;
	}

	if (!self) {
		if (!headers.etag.empty())
			config.SetString(L"etag", std::to_wstring(item.catalog.id).c_str(), headers.etag);
		config.SetString(L"map", folder.c_str(), std::to_wstring(item.catalog.id));
		if (item.catalog.version.valid)
			config.SetString(L"installed", folder.c_str(), item.catalog.version.ToString());
	}

	setStatus(ItemStatus::Downloaded, Tr(TextId::StDownloaded), 100);
	item.status = ItemStatus::Downloaded;
	item.packagePath = packageFile;
	return true;
}

bool Updater::CheckSelfUpdate()
{
	if (selfManifestUrl.empty())
		return false;
	if (cancelFlag)
		return false;

	SetPhase(Tr(TextId::PhaseSelfCheck), L"", 58);

	std::string text;
	std::wstring error;
	HttpOptions options;
	options.cancel = &cancelFlag;
	if (!HttpGetText(selfManifestUrl, text, error, options))
		return false;

	Version version;
	std::wstring url;
	ParseSelfManifest(Utf8ToWide(text), version, url);
	if (!version.valid || url.empty())
		return false;

	selfLatestVersion = version;
	selfDownloadUrl = url;
	return true;
}

bool Updater::Check()
{
	{
		std::lock_guard<std::mutex> lock(mutex);
		if (state.busy)
			return false;
		state.busy = true;
		state.failed = 0;
		state.percent = 0;
		state.phase = Tr(TextId::PhaseChecking);
		state.detail.clear();
	}
	cancelFlag = false;
	Notify();

	bool ok = FetchCatalog();
	if (cancelFlag) {
		{
			std::lock_guard<std::mutex> lock(mutex);
			state.busy = false;
			state.phase = Tr(TextId::PhaseCanceled);
		}
		Notify();
		return false;
	}

	CheckSelfUpdate();
	if (cancelFlag) {
		{
			std::lock_guard<std::mutex> lock(mutex);
			state.busy = false;
			state.phase = Tr(TextId::PhaseCanceled);
		}
		Notify();
		return false;
	}

	EvaluateItems(true);
	Notify();

	bool autoDownload = config.GetBool(L"general", L"AutoDownload", true);
	if (ok && autoDownload) {
		std::vector<size_t> queue;
		{
			std::lock_guard<std::mutex> lock(mutex);
			for (size_t i = 0; i < items.size(); ++i) {
				if (items[i].status == ItemStatus::UpdateAvailable)
					queue.push_back(i);
			}
		}

		for (size_t index : queue) {
			if (cancelFlag)
				break;

			UpdateItem item;
			{
				std::lock_guard<std::mutex> lock(mutex);
				if (index >= items.size() || items[index].status != ItemStatus::UpdateAvailable)
					continue;
				item = items[index];
			}
			DownloadItem(item);
		}
	}

	bool autoInstall = config.GetBool(L"general", L"AutoInstall", true);
	if (autoInstall && !cancelFlag && DownloadedCount() > 0) {
		std::wstring ignored;
		InstallDownloaded(ignored);
		if (HasSelfUpdate())
			InstallSelf(true, ignored);
	}

	config.SetString(L"general", L"LastCheck", Today());
	{
		std::lock_guard<std::mutex> lock(mutex);
		state.busy = false;
		state.percent = 100;
		state.phase = ok ? Tr(TextId::PhaseChecked) : Tr(TextId::PhaseCheckFailed);
		state.detail.clear();
		state.lastCheck = Today();
	}
	Notify();
	return ok;
}

bool Updater::DownloadOne(const std::wstring& folder)
{
	UpdateItem item;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if (state.busy)
			return false;
		for (const UpdateItem& current : items) {
			if (current.local.folder == folder) {
				item = current;
				break;
			}
		}
		if (item.local.folder.empty() || !item.matched || IsIgnored(item.local.folder))
			return false;
		if (item.status == ItemStatus::Downloaded)
			return true;
		state.busy = true;
	}
	cancelFlag = false;
	Notify();

	bool ok = DownloadItem(item);

	{
		std::lock_guard<std::mutex> lock(mutex);
		state.busy = false;
		state.percent = 100;
		state.detail.clear();
		state.phase = ok ? Tr(TextId::PhaseDownloaded) : Tr(TextId::PhaseDownloadFailed);
	}
	Notify();
	return ok;
}

bool Updater::InstallPackage(const std::wstring& packagePath, std::wstring& error)
{
	if (!FileExists(packagePath)) {
		error = Format(TextId::ErrPackageMissing, { packagePath });
		return false;
	}

	// 直接交给当前 AIMP.exe，绕过系统文件关联，避免弹出“选择应用程序”。
	wchar_t exePath[MAX_PATH] = {};
	GetModuleFileNameW(nullptr, exePath, _countof(exePath));
	if (exePath[0] == L'\0') {
		error = Format(TextId::ErrHandoffFailed, { std::to_wstring(GetLastError()) });
		return false;
	}

	std::wstring commandLine = L"\"" + std::wstring(exePath) + L"\" \"" + packagePath + L"\"";

	STARTUPINFOW startup = {};
	startup.cb = sizeof(startup);
	PROCESS_INFORMATION process = {};
	std::vector<wchar_t> buffer(commandLine.begin(), commandLine.end());
	buffer.push_back(L'\0');

	if (CreateProcessW(exePath, buffer.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr,
		&startup, &process)) {
		CloseHandle(process.hThread);
		CloseHandle(process.hProcess);
		return true;
	}

	error = Format(TextId::ErrHandoffFailed, { std::to_wstring(GetLastError()) });
	return false;
}

void Updater::RefreshTexts()
{
	EvaluateItems(false);
	Notify();
}

std::wstring Updater::PluginsSignature() const
{
	std::wstring result;
	for (const std::wstring& dir : pluginDirectories)
		result += dir + L"=" + TreeSignature(dir) + L";";
	return result;
}

bool Updater::WaitForInstallChange(const std::wstring& before, int timeoutMs,
	const std::function<void()>& pump)
{
	const ULONGLONG start = GetTickCount64();
	while (GetTickCount64() - start < (ULONGLONG)timeoutMs) {
		Sleep(kInstallPollMs);
		if (pump)
			pump();
		if (cancelFlag)
			return false;
		if (PluginsSignature() != before)
			return true;
	}
	return false;
}

bool Updater::InstallDownloaded(std::wstring& error, const std::function<void()>& pump)
{
	std::vector<std::wstring> packages;
	std::vector<std::wstring> names;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if (state.busy)
			return false;
		cancelFlag = false;
		state.busy = true;
		state.failed = 0;
		state.detail.clear();

		for (const UpdateItem& item : items) {
			if (item.isSelf)
				continue;
			if (item.status == ItemStatus::Downloaded && !item.packagePath.empty()) {
				packages.push_back(item.packagePath);
				names.push_back(item.local.displayName);
			}
		}
	}

	if (packages.empty()) {
		{
			std::lock_guard<std::mutex> lock(mutex);
			state.busy = false;
		}
		error = Tr(TextId::ErrNothingDownloaded);
		Notify();
		return false;
	}

	// AIMP 官方安装器一次只处理一个包，所以按顺序交：一个装完（目录真的变了）再交下一个
	bool allOk = true;
	for (size_t i = 0; i < packages.size(); ++i) {
		if (cancelFlag) {
			allOk = false;
			error = Tr(TextId::ErrInstallCanceled);
			break;
		}

		const std::wstring progress = std::to_wstring(i + 1) + L"/" + std::to_wstring(packages.size());
		SetPhase(Format(TextId::PhaseInstallHandoff, { progress }), names[i],
			(int)(i * 100 / packages.size()));

		const std::wstring before = PluginsSignature();
		std::wstring oneError;
		if (!InstallPackage(packages[i], oneError)) {
			allOk = false;
			error = oneError;
			break;
		}

		SetPhase(Format(TextId::PhaseInstallWaiting, { progress }),
			Format(TextId::PhaseInstallWaitHint, { names[i] }), (int)(i * 100 / packages.size()));

		if (!WaitForInstallChange(before, kInstallTimeoutMs, pump)) {
			allOk = false;
			error = Format(TextId::ErrInstallTimeout, { names[i] });
			break;
		}

		{
			std::lock_guard<std::mutex> lock(mutex);
			for (UpdateItem& item : items) {
				if (!item.isSelf && item.packagePath == packages[i]) {
					item.statusText = Tr(TextId::StInstalledByAimp);
					item.packagePath.clear();
				}
			}
		}
		// 确认装好才删包；失败/超时的留着自己重试
		DeleteFileW(packages[i].c_str());
		Notify();
	}

	// 装完重新读一遍本地版本
	EvaluateItems(false);

	{
		std::lock_guard<std::mutex> lock(mutex);
		state.busy = false;
		state.percent = 100;
		state.phase = allOk ? Tr(TextId::PhaseInstallDone) : Tr(TextId::PhaseInstallIncomplete);
		state.detail = allOk ? std::wstring() : error;
	}
	Notify();
	return allOk;
}

int Updater::ClearCache()
{
	bool keepSelf = false;
	{
		std::lock_guard<std::mutex> lock(mutex);
		for (const UpdateItem& item : items) {
			if (item.isSelf && item.status == ItemStatus::Downloaded) {
				keepSelf = true;
				break;
			}
		}
	}

	int deleted = 0;
	WIN32_FIND_DATAW data = {};
	const std::wstring pattern = JoinPath(cacheDir, L"*.aimppack");
	HANDLE find = FindFirstFileW(pattern.c_str(), &data);
	if (find != INVALID_HANDLE_VALUE) {
		do {
			if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
				continue;
			// 自身更新已经排好队，包不能删
			if (keepSelf && _wcsicmp(data.cFileName, L"self.aimppack") == 0)
				continue;
			if (DeleteFileW(JoinPath(cacheDir, data.cFileName).c_str()))
				++deleted;
		} while (FindNextFileW(find, &data));
		FindClose(find);
	}
	return deleted;
}

bool Updater::IsIgnored(const std::wstring& folder) const
{
	return config.GetBool(L"ignore", folder.c_str(), false);
}

void Updater::SetIgnored(const std::wstring& folder, bool ignored)
{
	config.SetBool(L"ignore", folder.c_str(), ignored);
}

bool Updater::HasSelfUpdate() const
{
	std::lock_guard<std::mutex> lock(mutex);
	for (const UpdateItem& item : items) {
		if (item.isSelf && item.status == ItemStatus::Downloaded && !item.packagePath.empty())
			return true;
	}
	return false;
}

bool Updater::InstallSelf(bool delayed, std::wstring& error)
{
	const std::wstring package = JoinPath(cacheDir, L"self.aimppack");
	if (!FileExists(package)) {
		error = Tr(TextId::ErrNoSelfPackage);
		return false;
	}

	if (!delayed)
		return InstallPackage(package, error);

	// 延迟几秒再调用当前 AIMP.exe：此时本窗口已关闭、DLL 调用栈已退出，
	// 不使用文件关联，避免系统弹出“选择应用程序”。
	wchar_t exePath[MAX_PATH] = {};
	GetModuleFileNameW(nullptr, exePath, _countof(exePath));
	if (exePath[0] == L'\0') {
		error = Format(TextId::ErrSelfLaunchFailed, { std::to_wstring(GetLastError()) });
		return false;
	}
	std::wstring commandLine = L"cmd.exe /c ping -n 4 127.0.0.1 >nul & start \"\" \"" +
		std::wstring(exePath) + L"\" \"" + package + L"\"";
	STARTUPINFOW startup = {};
	startup.cb = sizeof(startup);
	startup.dwFlags = STARTF_USESHOWWINDOW;
	startup.wShowWindow = SW_HIDE;
	PROCESS_INFORMATION process = {};

	std::vector<wchar_t> buffer(commandLine.begin(), commandLine.end());
	buffer.push_back(L'\0');

	if (!CreateProcessW(nullptr, buffer.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
		nullptr, nullptr, &startup, &process)) {
		error = Format(TextId::ErrSelfLaunchFailed, { std::to_wstring(GetLastError()) });
		return false;
	}

	CloseHandle(process.hThread);
	CloseHandle(process.hProcess);

	{
		std::lock_guard<std::mutex> lock(mutex);
		for (UpdateItem& item : items) {
			if (item.isSelf) {
				item.statusText = Tr(TextId::PhaseSelfScheduledHint);
				item.packagePath.clear();
			}
		}
		state.phase = Tr(TextId::PhaseSelfScheduled);
		state.detail.clear();
	}
	Notify();
	return true;
}
