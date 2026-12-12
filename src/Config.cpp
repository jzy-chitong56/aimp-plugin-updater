#include "Config.h"

#include <windows.h>

bool Config::GetBool(const wchar_t* section, const wchar_t* key, bool defaultValue) const
{
	return GetInt(section, key, defaultValue ? 1 : 0) != 0;
}

void Config::SetBool(const wchar_t* section, const wchar_t* key, bool value)
{
	SetInt(section, key, value ? 1 : 0);
}

int Config::GetInt(const wchar_t* section, const wchar_t* key, int defaultValue) const
{
	return (int)GetPrivateProfileIntW(section, key, defaultValue, iniPath.c_str());
}

void Config::SetInt(const wchar_t* section, const wchar_t* key, int value)
{
	SetString(section, key, std::to_wstring(value));
}

std::wstring Config::GetString(const wchar_t* section, const wchar_t* key, const std::wstring& defaultValue) const
{
	wchar_t buffer[4096] = {};
	DWORD length = GetPrivateProfileStringW(section, key, defaultValue.c_str(), buffer, _countof(buffer), iniPath.c_str());
	if (length == 0)
		return defaultValue;
	return std::wstring(buffer, length);
}

void Config::SetString(const wchar_t* section, const wchar_t* key, const std::wstring& value)
{
	WritePrivateProfileStringW(section, key, value.c_str(), iniPath.c_str());
}

void Config::DeleteValue(const wchar_t* section, const wchar_t* key)
{
	WritePrivateProfileStringW(section, key, nullptr, iniPath.c_str());
}
