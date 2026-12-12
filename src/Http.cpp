#include "Http.h"

#include "Util.h"

#include <winhttp.h>

#include <algorithm>
#include <vector>


namespace
{
	std::wstring ErrorText(DWORD code)
	{
		wchar_t* buffer = nullptr;
		DWORD length = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
			FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, code, 0, (LPWSTR)&buffer, 0, nullptr);
		std::wstring text;
		if (length && buffer) {
			text.assign(buffer, length);
			LocalFree(buffer);
			text = Trim(text);
		}
		if (text.empty())
			text = L"错误码 " + std::to_wstring(code);
		return text;
	}

	std::wstring QueryHeader(HINTERNET request, DWORD header)
	{
		wchar_t buffer[1024] = {};
		DWORD size = sizeof(buffer);
		if (WinHttpQueryHeaders(request, header, WINHTTP_HEADER_NAME_BY_INDEX, buffer, &size, WINHTTP_NO_HEADER_INDEX))
			return Trim(buffer);
		return std::wstring();
	}

	struct RequestHandles
	{
		HINTERNET session = nullptr;
		HINTERNET connect = nullptr;
		HINTERNET request = nullptr;

		~RequestHandles()
		{
			if (request)
				WinHttpCloseHandle(request);
			if (connect)
				WinHttpCloseHandle(connect);
			if (session)
				WinHttpCloseHandle(session);
		}
	};

	bool CreateRequest(const std::wstring& url, const std::wstring& method, RequestHandles& handles, std::wstring& error)
	{
		URL_COMPONENTS components = {};
		components.dwStructSize = sizeof(components);
		wchar_t host[256] = {};
		wchar_t path[4096] = {};
		wchar_t extra[2048] = {};
		components.lpszHostName = host;
		components.dwHostNameLength = _countof(host) - 1;
		components.lpszUrlPath = path;
		components.dwUrlPathLength = _countof(path) - 1;
		components.lpszExtraInfo = extra;
		components.dwExtraInfoLength = _countof(extra) - 1;

		if (!WinHttpCrackUrl(url.c_str(), 0, 0, &components)) {
			error = L"无法解析链接: " + url;
			return false;
		}

		handles.session = WinHttpOpen(L"AIMP-Plugin-Updater/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
			WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
		if (!handles.session) {
			error = L"无法初始化 WinHTTP: " + ErrorText(GetLastError());
			return false;
		}

		WinHttpSetTimeouts(handles.session, 15000, 15000, 30000, 120000);

		handles.connect = WinHttpConnect(handles.session, host, components.nPort, 0);
		if (!handles.connect) {
			error = L"无法连接服务器: " + ErrorText(GetLastError());
			return false;
		}

		std::wstring target = std::wstring(path) + extra;
		DWORD flags = components.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
		handles.request = WinHttpOpenRequest(handles.connect, method.c_str(), target.c_str(), nullptr,
			WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
		if (!handles.request) {
			error = L"无法创建请求: " + ErrorText(GetLastError());
			return false;
		}

		if (!WinHttpSendRequest(handles.request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
			WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
			error = L"发送请求失败: " + ErrorText(GetLastError());
			return false;
		}

		if (!WinHttpReceiveResponse(handles.request, nullptr)) {
			error = L"接收响应失败: " + ErrorText(GetLastError());
			return false;
		}

		DWORD status = 0;
		DWORD size = sizeof(status);
		if (WinHttpQueryHeaders(handles.request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
			WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX)) {
			if (status < 200 || status >= 300) {
				error = L"服务器返回 HTTP " + std::to_wstring(status);
				return false;
			}
		}

		return true;
	}

	bool ReadBody(HINTERNET request, long long totalFromHeader, const HttpOptions& options,
		std::vector<unsigned char>* memory, HANDLE file, std::wstring& error)
	{
		std::vector<unsigned char> buffer(64 * 1024);
		long long total = 0;

		for (;;) {
			if (options.cancel && options.cancel->load()) {
				error = L"已取消";
				return false;
			}

			DWORD available = 0;
			if (!WinHttpQueryDataAvailable(request, &available)) {
				error = L"读取数据失败: " + ErrorText(GetLastError());
				return false;
			}
			if (available == 0)
				break;

			DWORD chunk = (std::min)(available, (DWORD)buffer.size());
			DWORD read = 0;
			if (!WinHttpReadData(request, buffer.data(), chunk, &read)) {
				error = L"读取数据失败: " + ErrorText(GetLastError());
				return false;
			}
			if (read == 0)
				break;

			total += read;
			if (memory)
				memory->insert(memory->end(), buffer.begin(), buffer.begin() + read);
			if (file != INVALID_HANDLE_VALUE) {
				DWORD written = 0;
				if (!WriteFile(file, buffer.data(), read, &written, nullptr) || written != read) {
					error = L"写入文件失败: " + ErrorText(GetLastError());
					return false;
				}
			}
			if (options.progress && !options.progress(total, totalFromHeader)) {
				error = L"已取消";
				return false;
			}
		}

		return true;
	}

	long long ContentLengthFromHeaders(HINTERNET request)
	{
		DWORD length = 0;
		DWORD size = sizeof(length);
		if (WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
			WINHTTP_HEADER_NAME_BY_INDEX, &length, &size, WINHTTP_NO_HEADER_INDEX))
			return (long long)length;
		return 0;
	}
}

bool HttpGetText(const std::wstring& url, std::string& out, std::wstring& error, const HttpOptions& options)
{
	RequestHandles handles;
	if (!CreateRequest(url, L"GET", handles, error))
		return false;

	std::vector<unsigned char> data;
	if (!ReadBody(handles.request, ContentLengthFromHeaders(handles.request), options, &data, INVALID_HANDLE_VALUE, error))
		return false;

	out.assign(data.begin(), data.end());
	return true;
}

bool HttpDownloadFile(const std::wstring& url, const std::wstring& path, std::wstring& error,
	const HttpOptions& options, HttpHeaders* headers)
{
	RequestHandles handles;
	if (!CreateRequest(url, L"GET", handles, error))
		return false;

	long long contentLength = ContentLengthFromHeaders(handles.request);
	if (headers) {
		headers->etag = QueryHeader(handles.request, WINHTTP_QUERY_ETAG);
		headers->lastModified = QueryHeader(handles.request, WINHTTP_QUERY_LAST_MODIFIED);
		headers->contentLength = contentLength;
	}

	std::wstring dir = DirName(path);
	if (!dir.empty())
		EnsureDir(dir);

	HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) {
		error = L"无法创建文件: " + path;
		return false;
	}

	bool ok = ReadBody(handles.request, contentLength, options, nullptr, file, error);
	CloseHandle(file);

	if (!ok) {
		DeleteFileW(path.c_str());
		return false;
	}
	return true;
}

bool HttpGetHeaders(const std::wstring& url, HttpHeaders& headers, std::wstring& error, const HttpOptions& options)
{
	RequestHandles handles;
	if (!CreateRequest(url, L"HEAD", handles, error))
		return false;

	if (options.cancel && options.cancel->load()) {
		error = L"已取消";
		return false;
	}

	headers.etag = QueryHeader(handles.request, WINHTTP_QUERY_ETAG);
	headers.lastModified = QueryHeader(handles.request, WINHTTP_QUERY_LAST_MODIFIED);
	headers.contentLength = ContentLengthFromHeaders(handles.request);
	return true;
}
