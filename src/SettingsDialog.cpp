#include "SettingsDialog.h"

#include "Util.h"

#include <commctrl.h>
#include <shellapi.h>
#include <windowsx.h>

#include <vector>


namespace
{
	const wchar_t* kWindowClass = L"AIMPPluginUpdaterSettings";
	const wchar_t* kWindowTitle = L"AIMP 插件更新器";

	const int ID_LIST = 100;
	const int ID_PROGRESS = 101;
	const int ID_SUMMARY = 102;
	const int ID_STATUS = 103;
	const int ID_CHECK = 200;
	const int ID_UPDATE = 201;
	const int ID_INSTALL = 202;
	const int ID_FOLDER = 203;
	const int ID_CLOSE = 204;
	const int ID_AUTOCHECK = 205;
	const int ID_AUTODOWNLOAD = 206;
	const int ID_AUTOINSTALL = 207;

	HBRUSH WindowBrush()
	{
		return (HBRUSH)(COLOR_BTNFACE + 1);
	}
}

SettingsDialog::SettingsDialog(Updater& updaterRef)
	: updater(updaterRef)
{
	HDC screen = GetDC(nullptr);
	dpi = GetDeviceCaps(screen, LOGPIXELSX);
	ReleaseDC(nullptr, screen);
	if (dpi <= 0)
		dpi = 96;
}

SettingsDialog::~SettingsDialog()
{
	closing = true;
	updater.Cancel();
	updater.SetNotifyWindow(nullptr);
	if (worker.joinable())
		worker.join();
	if (window && IsWindow(window))
		DestroyWindow(window);
}

int SettingsDialog::Scale(int value) const
{
	return MulDiv(value, dpi, 96);
}

void SettingsDialog::RegisterWindowClass()
{
	static bool registered = false;
	if (registered)
		return;

	WNDCLASSEXW wc = {};
	wc.cbSize = sizeof(wc);
	wc.style = CS_DBLCLKS;
	wc.lpfnWndProc = &SettingsDialog::WndProc;
	wc.hInstance = GetModuleHandleW(nullptr);
	wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
	wc.hbrBackground = WindowBrush();
	wc.lpszClassName = kWindowClass;
	wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
	RegisterClassExW(&wc);
	registered = true;
}

void SettingsDialog::ShowModal(HWND parentWindow)
{
	RegisterWindowClass();

	INITCOMMONCONTROLSEX controls = { sizeof(controls), ICC_LISTVIEW_CLASSES | ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES };
	InitCommonControlsEx(&controls);

	parent = parentWindow;

	RECT parentRect = {};
	GetWindowRect(parentWindow, &parentRect);
	int width = Scale(900);
	int height = Scale(560);
	int x = parentRect.left + ((parentRect.right - parentRect.left) - width) / 2;
	int y = parentRect.top + ((parentRect.bottom - parentRect.top) - height) / 2;

	window = CreateWindowExW(WS_EX_DLGMODALFRAME, kWindowClass, kWindowTitle,
		WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN,
		x, y, width, height, parentWindow, nullptr, GetModuleHandleW(nullptr), this);
	if (!window)
		return;

	updater.SetNotifyWindow(window);
	EnableWindow(parentWindow, FALSE);

	ShowWindow(window, SW_SHOW);
	SetForegroundWindow(window);
	Refresh();

	MSG msg = {};
	while (!closing && GetMessageW(&msg, nullptr, 0, 0) > 0) {
		if (msg.message == WM_QUIT) {
			PostQuitMessage((int)msg.wParam);
			break;
		}
		if (!IsDialogMessageW(window, &msg)) {
			TranslateMessage(&msg);
			DispatchMessageW(&msg);
		}
	}

	updater.SetNotifyWindow(nullptr);

	if (window && IsWindow(window))
		DestroyWindow(window);
	window = nullptr;

	if (parentWindow && IsWindow(parentWindow)) {
		EnableWindow(parentWindow, TRUE);
		SetActiveWindow(parentWindow);
	}
}

void SettingsDialog::CreateControls()
{
	HFONT font = nullptr;
	NONCLIENTMETRICSW metrics = {};
	metrics.cbSize = sizeof(metrics);
	if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0))
		font = CreateFontIndirectW(&metrics.lfMessageFont);

	list = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
		WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_LIST, GetModuleHandleW(nullptr), nullptr);
	ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);

	struct Column { const wchar_t* text; int width; };
	const Column columns[] = { { L"插件", 320 }, { L"本地版本", 100 }, { L"最新版本", 110 }, { L"状态", 300 } };
	for (int i = 0; i < 4; ++i) {
		LVCOLUMNW column = {};
		column.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
		column.pszText = const_cast<wchar_t*>(columns[i].text);
		column.cx = Scale(columns[i].width);
		column.iSubItem = i;
		ListView_InsertColumn(list, i, &column);
	}

	progress = CreateWindowExW(0, PROGRESS_CLASSW, L"", WS_CHILD | WS_VISIBLE | PBS_SMOOTH,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_PROGRESS, GetModuleHandleW(nullptr), nullptr);
	SendMessageW(progress, PBM_SETRANGE, 0, MAKELPARAM(0, 100));
	SendMessageW(progress, PBM_SETPOS, 0, 0);

	summary = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_ENDELLIPSIS,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_SUMMARY, GetModuleHandleW(nullptr), nullptr);

	status = CreateWindowExW(0, L"STATIC", L"就绪", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_ENDELLIPSIS,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_STATUS, GetModuleHandleW(nullptr), nullptr);

	checkButton = CreateWindowExW(0, L"BUTTON", L"检查更新", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_CHECK, GetModuleHandleW(nullptr), nullptr);
	updateButton = CreateWindowExW(0, L"BUTTON", L"更新所选", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_UPDATE, GetModuleHandleW(nullptr), nullptr);
	installButton = CreateWindowExW(0, L"BUTTON", L"安装已下载", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_INSTALL, GetModuleHandleW(nullptr), nullptr);
	folderButton = CreateWindowExW(0, L"BUTTON", L"打开插件目录", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_FOLDER, GetModuleHandleW(nullptr), nullptr);
	closeButton = CreateWindowExW(0, L"BUTTON", L"关闭", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_CLOSE, GetModuleHandleW(nullptr), nullptr);

	autoCheckBox = CreateWindowExW(0, L"BUTTON", L"启动时自动检查",
		WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_AUTOCHECK, GetModuleHandleW(nullptr), nullptr);
	autoDownloadBox = CreateWindowExW(0, L"BUTTON", L"自动下载新版本",
		WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_AUTODOWNLOAD, GetModuleHandleW(nullptr), nullptr);
	autoInstallBox = CreateWindowExW(0, L"BUTTON", L"自动安装（调 AIMP 安装）",
		WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_AUTOINSTALL, GetModuleHandleW(nullptr), nullptr);

	Config& config = updater.GetConfig();
	Button_SetCheck(autoCheckBox, config.GetBool(L"general", L"AutoCheck", true) ? BST_CHECKED : BST_UNCHECKED);
	Button_SetCheck(autoDownloadBox, config.GetBool(L"general", L"AutoDownload", true) ? BST_CHECKED : BST_UNCHECKED);
	Button_SetCheck(autoInstallBox, config.GetBool(L"general", L"AutoInstall", false) ? BST_CHECKED : BST_UNCHECKED);

	if (font) {
		for (HWND control : { list, progress, summary, status, checkButton, updateButton, installButton,
			folderButton, closeButton, autoCheckBox, autoDownloadBox, autoInstallBox })
			SendMessageW(control, WM_SETFONT, (WPARAM)font, TRUE);
	}
}

void SettingsDialog::Layout()
{
	RECT client = {};
	GetClientRect(window, &client);

	const int margin = Scale(12);
	const int buttonHeight = Scale(28);
	const int rowHeight = Scale(20);
	const int gap = Scale(6);

	int width = client.right - client.left;
	int height = client.bottom - client.top;

	int right = width - margin;
	int checkTop = margin - Scale(2);
	int installBoxX = right - Scale(172);
	int downloadBoxX = installBoxX - gap - Scale(142);
	int autoCheckX = downloadBoxX - gap - Scale(142);

	MoveWindow(autoInstallBox, installBoxX, checkTop, Scale(172), rowHeight, TRUE);
	MoveWindow(autoDownloadBox, downloadBoxX, checkTop, Scale(142), rowHeight, TRUE);
	MoveWindow(autoCheckBox, autoCheckX, checkTop, Scale(142), rowHeight, TRUE);
	MoveWindow(summary, margin, margin, autoCheckX - margin - gap, rowHeight, TRUE);

	int buttonsY = height - margin - buttonHeight;
	int statusY = buttonsY - gap - rowHeight;
	int progressY = statusY - gap - Scale(18);
	int listY = margin + rowHeight + gap;
	int listHeight = progressY - gap - listY;
	if (listHeight < Scale(120))
		listHeight = Scale(120);

	MoveWindow(list, margin, listY, width - margin * 2, listHeight, TRUE);
	MoveWindow(progress, margin, progressY, width - margin * 2, Scale(18), TRUE);
	MoveWindow(status, margin, statusY, width - margin * 2, rowHeight, TRUE);

	int x = margin;
	MoveWindow(checkButton, x, buttonsY, Scale(96), buttonHeight, TRUE);
	x += Scale(96) + gap;
	MoveWindow(updateButton, x, buttonsY, Scale(96), buttonHeight, TRUE);
	x += Scale(96) + gap;
	MoveWindow(installButton, x, buttonsY, Scale(112), buttonHeight, TRUE);
	x += Scale(112) + gap;
	MoveWindow(folderButton, x, buttonsY, Scale(118), buttonHeight, TRUE);

	MoveWindow(closeButton, right - Scale(88), buttonsY, Scale(88), buttonHeight, TRUE);
}

void SettingsDialog::StartWorker(std::function<void()> task)
{
	if (worker.joinable())
		worker.join();
	worker = std::thread([this, task]() {
		try {
			task();
		} catch (...) {
		}
	});
}

void SettingsDialog::UpdateButtons()
{
	std::vector<UpdateItem> items;
	UpdateState state;
	updater.Snapshot(items, state);

	bool busy = state.busy;
	EnableWindow(checkButton, !busy);
	EnableWindow(updateButton, !busy);

	int selected = ListView_GetNextItem(list, -1, LVNI_SELECTED);
	bool canUpdate = false;
	if (selected >= 0) {
		LVITEMW item = {};
		item.mask = LVIF_PARAM;
		item.iItem = selected;
		if (ListView_GetItem(list, &item) && item.lParam >= 0 && (size_t)item.lParam < items.size()) {
			const UpdateItem& current = items[(size_t)item.lParam];
			canUpdate = current.matched && (current.status == ItemStatus::UpdateAvailable ||
				current.status == ItemStatus::Unknown || current.status == ItemStatus::Failed);
		}
	}
	EnableWindow(updateButton, !busy && canUpdate);
	EnableWindow(installButton, !busy && updater.DownloadedCount() > 0);
}

void SettingsDialog::Refresh()
{
	std::vector<UpdateItem> items;
	UpdateState state;
	updater.Snapshot(items, state);

	int rowCount = ListView_GetItemCount(list);
	if (rowCount != (int)items.size()) {
		ListView_DeleteAllItems(list);
		for (int i = 0; i < (int)items.size(); ++i) {
			LVITEMW item = {};
			item.mask = LVIF_TEXT | LVIF_PARAM;
			item.iItem = i;
			item.pszText = const_cast<wchar_t*>(items[i].local.displayName.c_str());
			item.lParam = i;
			ListView_InsertItem(list, &item);
		}
	}

	for (int i = 0; i < (int)items.size(); ++i) {
		const UpdateItem& current = items[i];
		std::wstring localVersion = current.local.versionText.empty() ? L"—" : current.local.versionText;
		std::wstring latest = current.latestVersionText.empty() ? L"—" : current.latestVersionText;
		ListView_SetItemText(list, i, 1, const_cast<wchar_t*>(localVersion.c_str()));
		ListView_SetItemText(list, i, 2, const_cast<wchar_t*>(latest.c_str()));
		ListView_SetItemText(list, i, 3, const_cast<wchar_t*>(current.statusText.c_str()));
	}

	int updatable = 0, downloaded = 0;
	for (const UpdateItem& item : items) {
		if (item.status == ItemStatus::UpdateAvailable)
			++updatable;
		if (item.status == ItemStatus::Downloaded)
			++downloaded;
	}

	int pluginCount = 0;
	for (const UpdateItem& item : items) {
		if (!item.isSelf)
			++pluginCount;
	}

	std::wstring summaryText = L"已安装 " + std::to_wstring(pluginCount) + L" 个插件";
	if (updatable)
		summaryText += L" · " + std::to_wstring(updatable) + L" 个有新版本";
	if (downloaded)
		summaryText += L" · " + std::to_wstring(downloaded) + L" 个已下载待安装";
	if (!state.lastCheck.empty())
		summaryText += L" · 上次检查 " + state.lastCheck;
	SetWindowTextW(summary, summaryText.c_str());

	std::wstring statusText = state.phase;
	if (!state.detail.empty())
		statusText += L" · " + state.detail;
	if (state.busy && state.percent > 0 && state.percent < 100)
		statusText += L" · " + std::to_wstring(state.percent) + L"%";
	SetWindowTextW(status, statusText.c_str());

	SendMessageW(progress, PBM_SETPOS, state.busy ? state.percent : (downloaded ? 100 : 0), 0);

	UpdateButtons();
}

void SettingsDialog::OnUpdateSelected()
{
	int selected = ListView_GetNextItem(list, -1, LVNI_SELECTED);
	if (selected < 0)
		return;

	std::vector<UpdateItem> items;
	UpdateState state;
	updater.Snapshot(items, state);
	if (state.busy)
		return;

	LVITEMW item = {};
	item.mask = LVIF_PARAM;
	item.iItem = selected;
	if (!ListView_GetItem(list, &item))
		return;
	if (item.lParam < 0 || (size_t)item.lParam >= items.size())
		return;

	const UpdateItem& current = items[(size_t)item.lParam];
	if (!current.matched)
		return;

	std::wstring folder = current.local.folder;
	StartWorker([this, folder]() { updater.DownloadOne(folder); });
}

void SettingsDialog::PumpMessages()
{
	// 等待 AIMP 安装时抽出消息，让窗口和进度条保持响应；刻意不派发 WM_CLOSE，
	// 避免安装进行中把窗口销毁、正在等待的代码失去宿主。
	MSG message;
	while (PeekMessageW(&message, nullptr, 0, WM_CLOSE - 1, PM_REMOVE)) {
		if (message.message == WM_QUIT) {
			PostQuitMessage((int)message.wParam);
			return;
		}
		TranslateMessage(&message);
		DispatchMessageW(&message);
	}
	while (PeekMessageW(&message, nullptr, WM_CLOSE + 1, 0xFFFFFFFF, PM_REMOVE)) {
		if (message.message == WM_QUIT) {
			PostQuitMessage((int)message.wParam);
			return;
		}
		TranslateMessage(&message);
		DispatchMessageW(&message);
	}
}

void SettingsDialog::OnInstall()
{
	int downloaded = updater.DownloadedCount();
	if (downloaded <= 0) {
		MessageBoxW(window, L"没有已下载的更新。先点“检查更新”下载。", kWindowTitle, MB_ICONINFORMATION);
		return;
	}

	std::wstring message = L"将把 " + std::to_wstring(downloaded) +
		L" 个安装包逐个交给 AIMP 官方安装程序，不需要重启。\n\n"
		L"每次交一个，等 AIMP 装完（插件目录发生变化）再交下一个。继续吗？";
	if (MessageBoxW(window, message.c_str(), kWindowTitle, MB_ICONQUESTION | MB_YESNO) != IDYES)
		return;

	std::wstring error;
	bool installed = updater.InstallDownloaded(error, [this]() { PumpMessages(); });
	bool selfPending = updater.HasSelfUpdate();

	if (!installed && !selfPending && !error.empty())
		MessageBoxW(window, error.c_str(), kWindowTitle, MB_ICONERROR);

	if (selfPending) {
		MessageBoxW(window,
			L"其余更新已交给 AIMP。\n更新器自身需要在本窗口关闭后安装，窗口即将关闭。",
			kWindowTitle, MB_ICONINFORMATION);
		updater.InstallSelf(true, error);
		closing = true;
		DestroyWindow(window);
		window = nullptr;
		return;
	}

	Refresh();

	// 装完再查一次，拿到安装后的真实版本
	if (installed)
		StartWorker([this]() { updater.Check(); });
}

LRESULT CALLBACK SettingsDialog::WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
	SettingsDialog* self = reinterpret_cast<SettingsDialog*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

	switch (message) {
	case WM_CREATE: {
		CREATESTRUCTW* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
		self = reinterpret_cast<SettingsDialog*>(create->lpCreateParams);
		SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)self);
		if (self) {
			self->window = hwnd;
			self->CreateControls();
			self->Layout();
		}
		return 0;
	}

	case WM_SIZE:
		if (self)
			self->Layout();
		return 0;

	case WM_GETMINMAXINFO: {
		if (self) {
			MINMAXINFO* info = reinterpret_cast<MINMAXINFO*>(lParam);
			info->ptMinTrackSize.x = self->Scale(780);
			info->ptMinTrackSize.y = self->Scale(460);
		}
		return 0;
	}

	case WM_COMMAND: {
		if (!self)
			break;
		switch (LOWORD(wParam)) {
		case ID_CHECK:
			self->StartWorker([self]() { self->updater.Check(); });
			return 0;
		case ID_UPDATE:
			self->OnUpdateSelected();
			return 0;
		case ID_INSTALL:
			self->OnInstall();
			return 0;
		case ID_FOLDER:
			ShellExecuteW(nullptr, L"open", self->updater.PluginsDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
			return 0;
		case ID_CLOSE:
			PostMessageW(hwnd, WM_CLOSE, 0, 0);
			return 0;
		case ID_AUTOCHECK:
			self->updater.GetConfig().SetBool(L"general", L"AutoCheck",
				Button_GetCheck(self->autoCheckBox) == BST_CHECKED);
			return 0;
		case ID_AUTODOWNLOAD:
			self->updater.GetConfig().SetBool(L"general", L"AutoDownload",
				Button_GetCheck(self->autoDownloadBox) == BST_CHECKED);
			return 0;
		case ID_AUTOINSTALL:
			self->updater.GetConfig().SetBool(L"general", L"AutoInstall",
				Button_GetCheck(self->autoInstallBox) == BST_CHECKED);
			return 0;
		default:
			break;
		}
		break;
	}

	case WM_NOTIFY: {
		if (!self)
			break;
		NMHDR* header = reinterpret_cast<NMHDR*>(lParam);
		if (header->idFrom == ID_LIST) {
			if (header->code == LVN_ITEMCHANGED) {
				self->UpdateButtons();
				return 0;
			}
			if (header->code == NM_DBLCLK) {
				self->OnUpdateSelected();
				return 0;
			}
		}
		break;
	}

	case WM_CLOSE: {
		if (!self)
			break;
		std::vector<UpdateItem> items;
		UpdateState state;
		self->updater.Snapshot(items, state);
		if (state.busy) {
			if (MessageBoxW(hwnd, L"正在检查或下载更新，确定要停止并关闭吗？", kWindowTitle,
				MB_ICONQUESTION | MB_YESNO) != IDYES)
				return 0;
			self->updater.Cancel();
		}
		self->closing = true;
		DestroyWindow(hwnd);
		return 0;
	}

	case WM_DESTROY:
		return 0;

	case WM_CTLCOLORSTATIC: {
		HDC dc = reinterpret_cast<HDC>(wParam);
		SetBkMode(dc, TRANSPARENT);
		return (LRESULT)WindowBrush();
	}

	default:
		if (message == kUpdaterNotifyMessage) {
			if (self && !self->closing)
				self->Refresh();
			return 0;
		}
		break;
	}

	return DefWindowProcW(hwnd, message, wParam, lParam);
}
