#include "Util.h"

#include <algorithm>

std::wstring Utf8ToWide(const std::string& s)
{
	if (s.empty())
		return std::wstring();
	int length = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
	std::wstring result(length, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &result[0], length);
	return result;
}

std::string WideToUtf8(const std::wstring& s)
{
	if (s.empty())
		return std::string();
	int length = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
	std::string result(length, '\0');
	WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), &result[0], length, nullptr, nullptr);
	return result;
}

std::wstring StripTrailingSlashes(const std::wstring& path)
{
	std::wstring result = path;
	while (result.size() > 1 && (result.back() == L'\\' || result.back() == L'/'))
		result.pop_back();
	return result;
}

std::wstring JoinPath(const std::wstring& a, const std::wstring& b)
{
	if (a.empty())
		return b;
	std::wstring result = StripTrailingSlashes(a);
	if (!result.empty() && result.back() != L'\\')
		result += L'\\';
	return result + b;
}

std::wstring DirName(const std::wstring& path)
{
	size_t pos = path.find_last_of(L"\\/");
	if (pos == std::wstring::npos)
		return std::wstring();
	return path.substr(0, pos);
}

std::wstring BaseName(const std::wstring& path)
{
	size_t pos = path.find_last_of(L"\\/");
	if (pos == std::wstring::npos)
		return path;
	return path.substr(pos + 1);
}

std::wstring ToLower(std::wstring s)
{
	std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return (wchar_t)towlower(c); });
	return s;
}

std::wstring Trim(const std::wstring& s)
{
	size_t begin = s.find_first_not_of(L" \t\r\n");
	if (begin == std::wstring::npos)
		return std::wstring();
	size_t end = s.find_last_not_of(L" \t\r\n");
	return s.substr(begin, end - begin + 1);
}

bool StartsWithI(const std::wstring& s, const std::wstring& prefix)
{
	if (s.size() < prefix.size())
		return false;
	return _wcsnicmp(s.c_str(), prefix.c_str(), prefix.size()) == 0;
}

bool FileExists(const std::wstring& path)
{
	DWORD attributes = GetFileAttributesW(path.c_str());
	return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

bool DirExists(const std::wstring& path)
{
	DWORD attributes = GetFileAttributesW(path.c_str());
	return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool EnsureDir(const std::wstring& path)
{
	if (DirExists(path))
		return true;
	std::wstring parent = DirName(path);
	if (!parent.empty() && parent != path && !DirExists(parent) && !EnsureDir(parent))
		return false;
	return CreateDirectoryW(path.c_str(), nullptr) != FALSE || GetLastError() == ERROR_ALREADY_EXISTS;
}

bool DeleteTree(const std::wstring& path)
{
	if (!DirExists(path))
		return true;

	WIN32_FIND_DATAW data;
	HANDLE find = FindFirstFileW(JoinPath(path, L"*").c_str(), &data);
	if (find != INVALID_HANDLE_VALUE) {
		do {
			if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0)
				continue;
			std::wstring child = JoinPath(path, data.cFileName);
			if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
				DeleteTree(child);
			} else {
				SetFileAttributesW(child.c_str(), FILE_ATTRIBUTE_NORMAL);
				DeleteFileW(child.c_str());
			}
		} while (FindNextFileW(find, &data));
		FindClose(find);
	}
	return RemoveDirectoryW(path.c_str()) != FALSE;
}

bool CopyTree(const std::wstring& src, const std::wstring& dst, std::wstring* error)
{
	if (!EnsureDir(dst)) {
		if (error)
			*error = L"无法创建目录: " + dst;
		return false;
	}

	WIN32_FIND_DATAW data;
	HANDLE find = FindFirstFileW(JoinPath(src, L"*").c_str(), &data);
	if (find == INVALID_HANDLE_VALUE)
		return true;

	do {
		if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0)
			continue;

		std::wstring from = JoinPath(src, data.cFileName);
		std::wstring to = JoinPath(dst, data.cFileName);
		if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
			if (!CopyTree(from, to, error)) {
				FindClose(find);
				return false;
			}
		} else {
			if (!CopyFileW(from.c_str(), to.c_str(), FALSE)) {
				if (error) {
					*error = L"复制文件失败: " + to + L" (错误码 " + std::to_wstring(GetLastError()) + L")";
				}
				FindClose(find);
				return false;
			}
		}
	} while (FindNextFileW(find, &data));

	FindClose(find);
	return true;
}

std::vector<std::wstring> ListSubDirs(const std::wstring& dir)
{
	std::vector<std::wstring> result;
	WIN32_FIND_DATAW data;
	HANDLE find = FindFirstFileW(JoinPath(dir, L"*").c_str(), &data);
	if (find == INVALID_HANDLE_VALUE)
		return result;

	do {
		if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0)
			continue;
		if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			result.push_back(data.cFileName);
	} while (FindNextFileW(find, &data));

	FindClose(find);
	std::sort(result.begin(), result.end());
	return result;
}

std::vector<std::wstring> FindFiles(const std::wstring& dir, const std::wstring& ext)
{
	std::vector<std::wstring> result;
	WIN32_FIND_DATAW data;
	HANDLE find = FindFirstFileW(JoinPath(dir, L"*" + ext).c_str(), &data);
	if (find == INVALID_HANDLE_VALUE)
		return result;

	do {
		if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
			result.push_back(JoinPath(dir, data.cFileName));
	} while (FindNextFileW(find, &data));

	FindClose(find);
	std::sort(result.begin(), result.end());
	return result;
}

bool ReadAllBytes(const std::wstring& path, std::vector<unsigned char>& out)
{
	HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
		OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE)
		return false;

	LARGE_INTEGER size;
	if (!GetFileSizeEx(file, &size) || size.QuadPart > (LONGLONG)256 * 1024 * 1024) {
		CloseHandle(file);
		return false;
	}

	out.resize((size_t)size.QuadPart);
	DWORD total = 0;
	bool ok = true;
	while (total < out.size()) {
		DWORD read = 0;
		if (!ReadFile(file, out.data() + total, (DWORD)(out.size() - total), &read, nullptr) || read == 0) {
			ok = false;
			break;
		}
		total += read;
	}
	CloseHandle(file);
	return ok;
}

bool WriteAllBytes(const std::wstring& path, const void* data, size_t size)
{
	std::wstring dir = DirName(path);
	if (!dir.empty())
		EnsureDir(dir);

	HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
		CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE)
		return false;

	DWORD written = 0;
	bool ok = WriteFile(file, data, (DWORD)size, &written, nullptr) != FALSE && written == size;
	CloseHandle(file);
	return ok;
}

bool ReadAllText(const std::wstring& path, std::string& out)
{
	std::vector<unsigned char> bytes;
	if (!ReadAllBytes(path, bytes))
		return false;
	out.assign(bytes.begin(), bytes.end());
	return true;
}

bool WriteAllText(const std::wstring& path, const std::string& text)
{
	return WriteAllBytes(path, text.data(), text.size());
}

std::wstring TrimVersionZeros(const std::vector<int>& parts)
{
	size_t count = parts.size();
	while (count > 1 && parts[count - 1] == 0)
		--count;

	std::wstring result;
	for (size_t i = 0; i < count; ++i) {
		if (i > 0)
			result += L'.';
		result += std::to_wstring(parts[i]);
	}
	return result;
}
