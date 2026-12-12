#pragma once

#include <string>
#include <vector>

#include "Version.h"

struct LocalPlugin
{
	std::wstring folder;      // Plugins 下的文件夹名
	std::wstring folderPath;
	std::wstring displayName; // 优先取 DLL 的 ProductName
	std::wstring versionText;
	Version version;
	bool has32 = false;
	bool has64 = false;
};

// 扫描传入的用户插件目录，包含根目录 DLL；同名插件去重
std::vector<LocalPlugin> ScanInstalledPlugins(const std::vector<std::wstring>& pluginDirectories);

// 读取单个 DLL 的版本资源（用于更新器自身）
bool ReadDllVersion(const std::wstring& path, Version& version, std::wstring& versionText);
