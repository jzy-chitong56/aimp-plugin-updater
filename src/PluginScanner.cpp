#include "PluginScanner.h"

#include "Util.h"

#include <windows.h>
#include <algorithm>


namespace
{
	struct Translation
	{
		WORD language = 0x0409;
		WORD codePage = 0x04B0;
	};

	bool GetTranslation(const std::wstring& path, Translation& translation)
	{
		DWORD handle = 0;
		DWORD size = GetFileVersionInfoSizeW(path.c_str(), &handle);
		if (size == 0)
			return false;

		std::vector<unsigned char> data(size);
		if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data()))
			return false;

		LPVOID value = nullptr;
		UINT length = 0;
		if (VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation", &value, &length) && value && length >= 4) {
			const WORD* words = static_cast<const WORD*>(value);
			translation.language = words[0];
			translation.codePage = words[1];
			return true;
		}
		return false;
	}

	std::wstring GetStringInfo(const std::vector<unsigned char>& data, const Translation& translation, const wchar_t* name)
	{
		wchar_t key[128];
		swprintf(key, _countof(key), L"\\StringFileInfo\\%04X%04X\\%s", translation.language, translation.codePage, name);

		LPVOID value = nullptr;
		UINT length = 0;
		if (VerQueryValueW(data.data(), key, &value, &length) && value && length > 1)
			return Trim(std::wstring(static_cast<const wchar_t*>(value)));

		return std::wstring();
	}

	struct VersionInfo
	{
		std::wstring versionText;
		Version version;
		std::wstring productName;
		std::wstring fileDescription;
	};

	VersionInfo ReadVersionInfo(const std::wstring& path)
	{
		VersionInfo info;

		DWORD handle = 0;
		DWORD size = GetFileVersionInfoSizeW(path.c_str(), &handle);
		if (size == 0)
			return info;

		std::vector<unsigned char> data(size);
		if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data()))
			return info;

		LPVOID value = nullptr;
		UINT length = 0;
		if (VerQueryValueW(data.data(), L"\\", &value, &length) && value && length >= sizeof(VS_FIXEDFILEINFO)) {
			const VS_FIXEDFILEINFO* fixed = static_cast<const VS_FIXEDFILEINFO*>(value);
			if (fixed->dwSignature == 0xFEEF04BD) {
				int parts[4] = {
					HIWORD(fixed->dwFileVersionMS), LOWORD(fixed->dwFileVersionMS),
					HIWORD(fixed->dwFileVersionLS), LOWORD(fixed->dwFileVersionLS)
				};
				info.version.numbers.assign(parts, parts + 4);
				info.version.valid = true;
				info.versionText = TrimVersionZeros(info.version.numbers);
			}
		}

		Translation translation;
		if (GetTranslation(path, translation)) {
			info.productName = GetStringInfo(data, translation, L"ProductName");
			info.fileDescription = GetStringInfo(data, translation, L"FileDescription");
		}

		return info;
	}
}

bool ReadDllVersion(const std::wstring& path, Version& version, std::wstring& versionText)
{
	VersionInfo info = ReadVersionInfo(path);
	if (!info.version.valid)
		return false;
	version = info.version;
	versionText = info.versionText;
	return true;
}

namespace
{
	void FindNestedDlls(const std::wstring& dir, std::vector<std::wstring>& result)
	{
		std::vector<std::wstring> files = FindFiles(dir, L".dll");
		result.insert(result.end(), files.begin(), files.end());
		for (const std::wstring& folder : ListSubDirs(dir)) {
			const std::wstring path = JoinPath(dir, folder);
			const DWORD attributes = GetFileAttributesW(path.c_str());
			if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0)
				FindNestedDlls(path, result);
		}
	}

	void ScanPluginDirectory(const std::wstring& pluginsDir, std::vector<LocalPlugin>& result)
	{
		if (!DirExists(pluginsDir))
			return;

		for (const std::wstring& folder : ListSubDirs(pluginsDir)) {
			if (!folder.empty() && folder[0] == L'.')
				continue;

			LocalPlugin plugin;
			plugin.folder = folder;
			plugin.folderPath = JoinPath(pluginsDir, folder);

			std::vector<std::wstring> dlls = FindFiles(plugin.folderPath, L".dll");
			std::vector<std::wstring> dlls64 = FindFiles(JoinPath(plugin.folderPath, L"x64"), L".dll");
			plugin.has32 = !dlls.empty();
			plugin.has64 = !dlls64.empty();

			std::wstring dllPath;
			for (const std::wstring& candidate : dlls) {
				VersionInfo info = ReadVersionInfo(candidate);
				if (info.version.valid) {
					dllPath = candidate;
					plugin.versionText = info.versionText;
					plugin.version = info.version;
					break;
				}
			}
			if (dllPath.empty() && !dlls.empty())
				dllPath = dlls.front();
			if (dllPath.empty() && !dlls64.empty())
				dllPath = dlls64.front();
			if (dllPath.empty()) {
				std::vector<std::wstring> nested;
				FindNestedDlls(plugin.folderPath, nested);
				if (!nested.empty())
					dllPath = nested.front();
			}

			if (dllPath.empty())
				continue;

			VersionInfo info = ReadVersionInfo(dllPath);
			if (plugin.versionText.empty()) {
				plugin.versionText = info.versionText;
				plugin.version = info.version;
			}
			plugin.displayName = !info.productName.empty() ? info.productName :
				(!info.fileDescription.empty() ? info.fileDescription : folder);

			result.push_back(plugin);
		}

		// AIMP 也允许插件直接以 Plugins\xxx.dll 的形式安装
		for (const std::wstring& dllPath : FindFiles(pluginsDir, L".dll")) {
			LocalPlugin plugin;
			plugin.folder = BaseName(dllPath);
			plugin.folderPath = pluginsDir;
			plugin.has32 = true;

			VersionInfo info = ReadVersionInfo(dllPath);
			plugin.versionText = info.versionText;
			plugin.version = info.version;
			plugin.displayName = !info.productName.empty() ? info.productName :
				(!info.fileDescription.empty() ? info.fileDescription : plugin.folder);
			result.push_back(plugin);
		}
	}
}

std::vector<LocalPlugin> ScanInstalledPlugins(const std::vector<std::wstring>& pluginDirectories)
{
	std::vector<LocalPlugin> result;
	for (const std::wstring& pluginsDir : pluginDirectories) {
		std::vector<std::wstring> scanned;
		ScanPluginDirectory(pluginsDir, scanned);

		for (const LocalPlugin& plugin : scanned) {
			bool duplicate = false;
			for (const LocalPlugin& existing : result) {
				if (_wcsicmp(existing.folder.c_str(), plugin.folder.c_str()) == 0) {
					duplicate = true;
					break;
				}
			}
			if (!duplicate)
				result.push_back(plugin);
		}
	}

	std::sort(result.begin(), result.end(), [](const LocalPlugin& a, const LocalPlugin& b) {
		return _wcsicmp(a.displayName.c_str(), b.displayName.c_str()) < 0;
	});

	return result;
}
