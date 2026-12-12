#include "SettingsDialog.h"

#include "Lang.h"
#include "Util.h"

#include <commctrl.h>
#include <shellapi.h>
#include <windowsx.h>

#include <vector>


namespace
{
	const wchar_t* kWindowClass = L"AIMPPluginUpdaterSettings";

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
	const int ID_LANGLABEL = 104;
	const UINT kCheckReportMessage = WM_APP + 0x52;

	const int ID_LANGCOMBO = 208;
	const int ID_CACHEFOLDER = 209;
	const int ID_CLEARCACHE = 210;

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

int SettingsDialog::MeasureText(HWND control, const std::wstring& text) const
{
	std::wstring value = text;
	if (value.empty()) {
		const int length = GetWindowTextLengthW(control);
		value.resize((size_t)length + 1);
		GetWindowTextW(control, &value[0], length + 1);
		value.resize((size_t)length);
	}

	HDC dc = GetDC(control);
	if (!dc)
		return (int)value.size() * Scale(8);
	HFONT font = reinterpret_cast<HFONT>(SendMessageW(control, WM_GETFONT, 0, 0));
	HGDIOBJ oldFont = font ? SelectObject(dc, font) : nullptr;
	SIZE size = {};
	GetTextExtentPoint32W(dc, value.c_str(), (int)value.size(), &size);
	if (oldFont)
		SelectObject(dc, oldFont);
	ReleaseDC(control, dc);
	return size.cx;
}

int SettingsDialog::ControlWidth(HWND control, int minimum, int padding) const
{
	return (std::max)(Scale(minimum), MeasureText(control, std::wstring()) + Scale(padding));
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
	int width = Scale(1040);
	int height = Scale(560);
	int x = parentRect.left + ((parentRect.right - parentRect.left) - width) / 2;
	int y = parentRect.top + ((parentRect.bottom - parentRect.top) - height) / 2;

	window = CreateWindowExW(WS_EX_DLGMODALFRAME, kWindowClass, Tr(TextId::AppTitle),
		WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN,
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
	ListView_SetExtendedListViewStyle(list,
		LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP | LVS_EX_CHECKBOXES);

	const TextId columnIds[] = { TextId::ColPlugin, TextId::ColLocal, TextId::ColLatest, TextId::ColStatus };
	const int columnWidths[] = { 320, 100, 110, 300 };
	for (int i = 0; i < 4; ++i) {
		LVCOLUMNW column = {};
		column.mask = LVCF_WIDTH | LVCF_SUBITEM | LVCF_TEXT | LVCF_FMT;
		column.cx = Scale(columnWidths[i]);
		column.iSubItem = i;
		column.fmt = LVCFMT_LEFT;
		column.pszText = const_cast<wchar_t*>(Tr(columnIds[i]));
		ListView_InsertColumn(list, i, &column);
	}

	progress = CreateWindowExW(0, PROGRESS_CLASSW, L"", WS_CHILD | WS_VISIBLE | PBS_SMOOTH,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_PROGRESS, GetModuleHandleW(nullptr), nullptr);
	SendMessageW(progress, PBM_SETRANGE, 0, MAKELPARAM(0, 100));
	SendMessageW(progress, PBM_SETPOS, 0, 0);

	summary = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_ENDELLIPSIS,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_SUMMARY, GetModuleHandleW(nullptr), nullptr);

	status = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_ENDELLIPSIS,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_STATUS, GetModuleHandleW(nullptr), nullptr);

	checkButton = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_CHECK, GetModuleHandleW(nullptr), nullptr);
	updateButton = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_UPDATE, GetModuleHandleW(nullptr), nullptr);
	installButton = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_INSTALL, GetModuleHandleW(nullptr), nullptr);
	folderButton = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_FOLDER, GetModuleHandleW(nullptr), nullptr);
	cacheButton = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_CACHEFOLDER, GetModuleHandleW(nullptr), nullptr);
	clearButton = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_CLEARCACHE, GetModuleHandleW(nullptr), nullptr);
	closeButton = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_CLOSE, GetModuleHandleW(nullptr), nullptr);

	autoCheckBox = CreateWindowExW(0, L"BUTTON", L"",
		WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_AUTOCHECK, GetModuleHandleW(nullptr), nullptr);
	autoDownloadBox = CreateWindowExW(0, L"BUTTON", L"",
		WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_AUTODOWNLOAD, GetModuleHandleW(nullptr), nullptr);
	autoInstallBox = CreateWindowExW(0, L"BUTTON", L"",
		WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_AUTOINSTALL, GetModuleHandleW(nullptr), nullptr);

	langLabel = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_RIGHT,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_LANGLABEL, GetModuleHandleW(nullptr), nullptr);
	langCombo = CreateWindowExW(0, L"COMBOBOX", L"",
		WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
		0, 0, 0, 0, window, (HMENU)(INT_PTR)ID_LANGCOMBO, GetModuleHandleW(nullptr), nullptr);

	Config& config = updater.GetConfig();
	Button_SetCheck(autoCheckBox, config.GetBool(L"general", L"AutoCheck", true) ? BST_CHECKED : BST_UNCHECKED);
	Button_SetCheck(autoDownloadBox, config.GetBool(L"general", L"AutoDownload", true) ? BST_CHECKED : BST_UNCHECKED);
	Button_SetCheck(autoInstallBox, config.GetBool(L"general", L"AutoInstall", true) ? BST_CHECKED : BST_UNCHECKED);

	if (font) {
		for (HWND control : { list, progress, summary, status, checkButton, updateButton, installButton,
			folderButton, cacheButton, clearButton, closeButton, autoCheckBox, autoDownloadBox, autoInstallBox, langLabel, langCombo })
			SendMessageW(control, WM_SETFONT, (WPARAM)font, TRUE);
	}

	UpdateTexts();
}

void SettingsDialog::UpdateTexts()
{
	SetWindowTextW(window, Tr(TextId::AppTitle));
	SetWindowTextW(checkButton, Tr(TextId::BtnCheck));
	SetWindowTextW(updateButton, Tr(TextId::BtnUpdateSelected));
	SetWindowTextW(installButton, Tr(TextId::BtnInstall));
	SetWindowTextW(folderButton, Tr(TextId::BtnOpenFolder));
	SetWindowTextW(cacheButton, Tr(TextId::BtnOpenCache));
	SetWindowTextW(clearButton, Tr(TextId::BtnClearCache));
	SetWindowTextW(closeButton, Tr(TextId::BtnClose));
	SetWindowTextW(autoCheckBox, Tr(TextId::ChkAutoCheck));
	SetWindowTextW(autoDownloadBox, Tr(TextId::ChkAutoDownload));
	SetWindowTextW(autoInstallBox, Tr(TextId::ChkAutoInstall));
	SetWindowTextW(langLabel, Tr(TextId::LangLabel));

	const TextId columnIds[] = { TextId::ColPlugin, TextId::ColLocal, TextId::ColLatest, TextId::ColStatus };
	for (int i = 0; i < 4; ++i) {
		LVCOLUMNW column = {};
		column.mask = LVCF_TEXT | LVCF_FMT;
		column.fmt = LVCFMT_LEFT;
		column.pszText = const_cast<wchar_t*>(Tr(columnIds[i]));
		ListView_SetColumn(list, i, &column);
	}

	// 用文案刷新时重建下拉项，保证“跟随 AIMP”等标签跟着语言走
	ComboBox_ResetContent(langCombo);
	ComboBox_AddString(langCombo, Tr(TextId::LangAuto));
	ComboBox_AddString(langCombo, Tr(TextId::LangZh));
	ComboBox_AddString(langCombo, Tr(TextId::LangEn));

	const std::wstring setting = CurrentLanguageSetting();
	ComboBox_SetCurSel(langCombo, setting == L"zh" ? 1 : (setting == L"en" ? 2 : 0));

	PostMessageW(window, WM_SIZE, 0, 0);
	Refresh();
}

void SettingsDialog::OnLanguageChanged()
{
	int index = ComboBox_GetCurSel(langCombo);
	if (index < 0 || index > 2)
		return;

	static const wchar_t* kSettings[] = { L"auto", L"zh", L"en" };
	const std::wstring setting = kSettings[index];

	ApplyLanguageSetting(setting);
	updater.GetConfig().SetString(L"general", L"Language", setting);
	updater.RefreshTexts();
	UpdateTexts();
}

void SettingsDialog::Layout()
{
	RECT client = {};
	GetClientRect(window, &client);

	const int margin = Scale(12);
	const int buttonHeight = Scale(28);
	const int rowHeight = Scale(20);
	const int gap = Scale(6);
	const int width = client.right - client.left;
	const int height = client.bottom - client.top;
	const int right = width - margin;
	const int checkTop = margin - Scale(2);

	// 顶部右侧控件按当前语言的真实文字宽度排列，避免英文画出控件边界。
	int comboWidth = Scale(136);
	for (TextId id : { TextId::LangAuto, TextId::LangZh, TextId::LangEn })
		comboWidth = (std::max)(comboWidth, MeasureText(langCombo, Tr(id)) + Scale(38));
	const int labelWidth = ControlWidth(langLabel, 50, 4);
	const int downloadWidth = ControlWidth(autoDownloadBox, 142, 24);
	const int autoCheckWidth = ControlWidth(autoCheckBox, 142, 24);
	const int comboX = right - comboWidth;
	const int labelX = comboX - gap - labelWidth;
	const int downloadX = labelX - gap - downloadWidth;
	const int autoCheckX = downloadX - gap - autoCheckWidth;
	MoveWindow(langCombo, comboX, checkTop, comboWidth, Scale(200), TRUE);
	MoveWindow(langLabel, labelX, checkTop + Scale(3), labelWidth, rowHeight, TRUE);
	MoveWindow(autoDownloadBox, downloadX, checkTop, downloadWidth, rowHeight, TRUE);
	MoveWindow(autoCheckBox, autoCheckX, checkTop, autoCheckWidth, rowHeight, TRUE);
	MoveWindow(summary, margin, margin, (std::max)(Scale(80), autoCheckX - margin - gap), rowHeight, TRUE);

	// 主操作与目录操作分成两行，英文再长也不会挤出窗口。
	const int utilityY = height - margin - buttonHeight;
	const int buttonsY = utilityY - gap - buttonHeight;
	const int statusY = buttonsY - gap - rowHeight;
	const int progressY = statusY - gap - Scale(18);
	const int listY = margin + rowHeight + gap;
	int listHeight = progressY - gap - listY;
	if (listHeight < Scale(100))
		listHeight = Scale(100);

	MoveWindow(list, margin, listY, width - margin * 2, listHeight, TRUE);
	MoveWindow(progress, margin, progressY, width - margin * 2, Scale(18), TRUE);
	MoveWindow(status, margin, statusY, width - margin * 2, rowHeight, TRUE);

	int x = margin;
	auto placeButton = [&](HWND button, int minimum) {
		const int buttonWidth = ControlWidth(button, minimum, 26);
		MoveWindow(button, x, buttonsY, buttonWidth, buttonHeight, TRUE);
		x += buttonWidth + gap;
	};
	placeButton(checkButton, 96);
	placeButton(updateButton, 96);
	placeButton(installButton, 112);

	const int autoInstallWidth = ControlWidth(autoInstallBox, 176, 24);
	MoveWindow(autoInstallBox, x, buttonsY + Scale(4), autoInstallWidth, rowHeight, TRUE);
	const int closeWidth = ControlWidth(closeButton, 88, 26);
	MoveWindow(closeButton, right - closeWidth, buttonsY, closeWidth, buttonHeight, TRUE);

	x = margin;
	auto placeUtility = [&](HWND button, int minimum) {
		const int buttonWidth = ControlWidth(button, minimum, 26);
		MoveWindow(button, x, utilityY, buttonWidth, buttonHeight, TRUE);
		x += buttonWidth + gap;
	};
	placeUtility(folderButton, 118);
	placeUtility(cacheButton, 118);
	placeUtility(clearButton, 104);

	// 状态列吃掉剩余空间，长文本仍由 ListView 的省略号和提示框处理。
	const int listWidth = width - margin * 2 - Scale(2);
	const int localWidth = (std::max)(Scale(100), MeasureText(list, Tr(TextId::ColLocal)) + Scale(24));
	const int latestWidth = (std::max)(Scale(110), MeasureText(list, Tr(TextId::ColLatest)) + Scale(24));
	const int nameWidth = (std::max)(Scale(220), listWidth * 34 / 100);
	ListView_SetColumnWidth(list, 0, nameWidth);
	ListView_SetColumnWidth(list, 1, localWidth);
	ListView_SetColumnWidth(list, 2, latestWidth);
	ListView_SetColumnWidth(list, 3, (std::max)(Scale(120), listWidth - nameWidth - localWidth - latestWidth));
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

std::vector<std::wstring> SettingsDialog::CheckedUpdatableFolders()
{
	std::vector<UpdateItem> items;
	UpdateState state;
	updater.Snapshot(items, state);

	std::vector<std::wstring> folders;
	const int rows = ListView_GetItemCount(list);
	for (int row = 0; row < rows; ++row) {
		if (!ListView_GetCheckState(list, row))
			continue;

		LVITEMW entry = {};
		entry.mask = LVIF_PARAM;
		entry.iItem = row;
		if (!ListView_GetItem(list, &entry) || entry.lParam < 0 || (size_t)entry.lParam >= items.size())
			continue;

		const UpdateItem& item = items[(size_t)entry.lParam];
		if (item.downloadable && item.status != ItemStatus::Downloaded && !item.local.folder.empty())
			folders.push_back(item.local.folder);
	}
	return folders;
}

void SettingsDialog::UpdateButtons()
{
	std::vector<UpdateItem> items;
	UpdateState state;
	updater.Snapshot(items, state);

	bool busy = state.busy;
	EnableWindow(checkButton, !busy);
	EnableWindow(updateButton, !busy);

	const bool canUpdate = !CheckedUpdatableFolders().empty();
	EnableWindow(updateButton, !busy && canUpdate);
	EnableWindow(installButton, !busy && updater.DownloadedCount() > 0);
	EnableWindow(clearButton, !busy);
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
		ListView_SetItemText(list, i, 0, const_cast<wchar_t*>(current.local.displayName.c_str()));
		std::wstring localVersion = current.local.versionText.empty() ? L"—" : current.local.versionText;
		std::wstring latest = current.latestVersionText.empty() ? L"—" : current.latestVersionText;
		ListView_SetItemText(list, i, 1, const_cast<wchar_t*>(localVersion.c_str()));
		ListView_SetItemText(list, i, 2, const_cast<wchar_t*>(latest.c_str()));
		ListView_SetItemText(list, i, 3, const_cast<wchar_t*>(current.statusText.c_str()));
	}

	// 默认全选：只有用户手动取消过的才不勾
	suppressCheckEvents = true;
	for (int i = 0; i < (int)items.size() && i < ListView_GetItemCount(list); ++i) {
		const bool actionable = items[i].downloadable && items[i].status != ItemStatus::Downloaded;
		const bool checked = actionable && excluded.find(items[i].local.folder) == excluded.end();
		ListView_SetCheckState(list, i, checked);
	}
	suppressCheckEvents = false;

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

	std::wstring summaryText = Format(TextId::SummaryInstalled, { std::to_wstring(pluginCount) });
	if (updatable)
		summaryText += L" · " + Format(TextId::SummaryUpdatable, { std::to_wstring(updatable) });
	if (downloaded)
		summaryText += L" · " + Format(TextId::SummaryDownloaded, { std::to_wstring(downloaded) });
	if (!state.lastCheck.empty())
		summaryText += L" · " + Format(TextId::SummaryLastCheck, { state.lastCheck });
	SetWindowTextW(summary, summaryText.c_str());

	std::wstring statusText = state.phase.empty() ? Tr(TextId::PhaseReady) : state.phase;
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
	std::vector<UpdateItem> items;
	UpdateState snapshotState;
	updater.Snapshot(items, snapshotState);
	if (snapshotState.busy)
		return;

	std::vector<std::wstring> folders = CheckedUpdatableFolders();
	if (folders.empty()) {
		bool anyChecked = false;
		for (int row = 0; row < ListView_GetItemCount(list); ++row) {
			if (ListView_GetCheckState(list, row)) {
				anyChecked = true;
				break;
			}
		}
		MessageBoxW(window, Tr(anyChecked ? TextId::MsgNoCheckedUpdate : TextId::MsgSelectPlugin),
			Tr(TextId::AppTitle), MB_ICONINFORMATION);
		return;
	}

	StartWorker([this, folders]() {
		for (const std::wstring& folder : folders) {
			if (!updater.DownloadOne(folder))
				break;
		}
	});
}

void SettingsDialog::OnCheck()
{
	StartWorker([this]() {
		updater.Check();
		PostMessageW(window, kCheckReportMessage, 0, 0);
	});
}

void SettingsDialog::OnIgnoreSelected(const std::wstring& folder, bool ignore)
{
	updater.SetIgnored(folder, ignore);
	updater.RefreshTexts();
	Refresh();
}

void SettingsDialog::ShowReport()
{
	std::vector<UpdateItem> items;
	UpdateState snapshotState;
	updater.Snapshot(items, snapshotState);

	int plugins = 0, updatable = 0, downloaded = 0, latest = 0, notInCatalog = 0, ignored = 0,
		unknown = 0, failed = 0;
	std::wstring failedNames;
	for (const UpdateItem& item : items) {
		if (item.isSelf)
			continue;
		++plugins;
		switch (item.status) {
		case ItemStatus::UpdateAvailable: ++updatable; break;
		case ItemStatus::Downloaded: ++downloaded; break;
		case ItemStatus::UpToDate: ++latest; break;
		case ItemStatus::NotMatched: ++notInCatalog; break;
		case ItemStatus::Ignored: ++ignored; break;
		case ItemStatus::Unknown: ++unknown; break;
		case ItemStatus::Failed:
			++failed;
			if (!failedNames.empty())
				failedNames += L", ";
			failedNames += item.local.displayName;
			break;
		default: break;
		}
	}

	std::wstring text = Format(TextId::ReportChecked, { std::to_wstring(plugins) });
	auto add = [&](TextId id, int count) {
		if (count > 0)
			text += L"\n" + Format(id, { std::to_wstring(count) });
	};
	add(TextId::ReportUpdatable, updatable);
	add(TextId::ReportDownloaded, downloaded);
	add(TextId::ReportLatest, latest);
	add(TextId::ReportNotInCatalog, notInCatalog);
	add(TextId::ReportIgnored, ignored);
	add(TextId::ReportUnknown, unknown);
	if (failed > 0)
		text += L"\n" + Format(TextId::ReportFailed, { std::to_wstring(failed), failedNames });
	std::wstring scanDirs;
	for (const std::wstring& dir : updater.PluginDirectories()) {
		if (!scanDirs.empty())
			scanDirs += L"\n";
		scanDirs += dir;
	}
	text += L"\n\n" + Format(TextId::ReportScanDirs, { scanDirs });
	text += L"\n\n" + std::wstring(Tr(TextId::ReportHint));

	MessageBoxW(window, text.c_str(), Tr(TextId::AppTitle), MB_ICONINFORMATION);
}


void SettingsDialog::OnOpenCache()
{
	ShellExecuteW(nullptr, L"open", updater.CacheDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void SettingsDialog::OnClearCache()
{
	if (MessageBoxW(window, Tr(TextId::ConfirmClearCache), Tr(TextId::AppTitle),
		MB_ICONQUESTION | MB_YESNO) != IDYES)
		return;

	const int deleted = updater.ClearCache();
	if (deleted <= 0) {
		MessageBoxW(window, Tr(TextId::MsgCacheEmpty), Tr(TextId::AppTitle), MB_ICONINFORMATION);
	} else {
		MessageBoxW(window, Format(TextId::MsgCacheCleared, { std::to_wstring(deleted) }).c_str(),
			Tr(TextId::AppTitle), MB_ICONINFORMATION);
	}
	updater.RefreshTexts();
	Refresh();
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
		MessageBoxW(window, Tr(TextId::MsgNoDownloadPending), Tr(TextId::AppTitle), MB_ICONINFORMATION);
		return;
	}

	std::wstring message = Format(TextId::ConfirmInstall, { std::to_wstring(downloaded) });
	if (MessageBoxW(window, message.c_str(), Tr(TextId::AppTitle), MB_ICONQUESTION | MB_YESNO) != IDYES)
		return;

	std::wstring error;
	bool installed = updater.InstallDownloaded(error, [this]() { PumpMessages(); });
	bool selfPending = updater.HasSelfUpdate();

	if (!installed && !selfPending && !error.empty())
		MessageBoxW(window, error.c_str(), Tr(TextId::AppTitle), MB_ICONERROR);

	if (selfPending) {
		MessageBoxW(window,
			Tr(TextId::MsgSelfWillClose),
			Tr(TextId::AppTitle), MB_ICONINFORMATION);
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
			self->OnCheck();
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
		case ID_CACHEFOLDER:
			self->OnOpenCache();
			return 0;
		case ID_CLEARCACHE:
			self->OnClearCache();
			return 0;
		case ID_LANGCOMBO:
			if (HIWORD(wParam) == CBN_SELCHANGE)
				self->OnLanguageChanged();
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
				NMLISTVIEW* change = reinterpret_cast<NMLISTVIEW*>(lParam);
				if (!self->suppressCheckEvents && change->iItem >= 0 &&
					((change->uOldState ^ change->uNewState) & LVIS_STATEIMAGEMASK) != 0) {
					std::vector<UpdateItem> items;
					UpdateState snapshotState;
					self->updater.Snapshot(items, snapshotState);
					LVITEMW entry = {};
					entry.mask = LVIF_PARAM;
					entry.iItem = change->iItem;
					if (ListView_GetItem(self->list, &entry) && entry.lParam >= 0 &&
						(size_t)entry.lParam < items.size()) {
						const std::wstring folder = items[(size_t)entry.lParam].local.folder;
						if (ListView_GetCheckState(self->list, change->iItem))
							self->excluded.erase(folder);
						else
							self->excluded.insert(folder);
					}
				}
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

	case WM_CONTEXTMENU: {
		if (!self || (HWND)wParam != self->list)
			break;

		LVHITTESTINFO hit = {};
		hit.pt.x = GET_X_LPARAM(lParam);
		hit.pt.y = GET_Y_LPARAM(lParam);
		ListView_SubItemHitTest(self->list, &hit);
		if (hit.iItem < 0)
			return 0;

		ListView_SetItemState(self->list, hit.iItem, LVIS_SELECTED | LVIS_FOCUSED,
			LVIS_SELECTED | LVIS_FOCUSED);

		std::vector<UpdateItem> items;
		UpdateState snapshotState;
		self->updater.Snapshot(items, snapshotState);
		LVITEMW entry = {};
		entry.mask = LVIF_PARAM;
		entry.iItem = hit.iItem;
		if (!ListView_GetItem(self->list, &entry) || entry.lParam < 0 ||
			(size_t)entry.lParam >= items.size())
			return 0;

		const UpdateItem& selected = items[(size_t)entry.lParam];
		const std::wstring folder = selected.local.folder;
		const bool ignored = self->updater.IsIgnored(folder);

		std::wstring releaseUrl;
		if (!selected.isSelf && selected.matched) {
			if (!selected.catalog.topicPath.empty())
				releaseUrl = L"https://aimp.ru" + selected.catalog.topicPath;
			else if (selected.catalog.id > 0)
				releaseUrl = L"https://aimp.ru/?do=catalog&os=desktop&id=2&rec_id=" +
					std::to_wstring(selected.catalog.id);
		}

		HMENU menu = CreatePopupMenu();
		AppendMenuW(menu, MF_STRING | (releaseUrl.empty() ? MF_GRAYED : 0), 2, Tr(TextId::MenuOpenRelease));
		AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
		AppendMenuW(menu, MF_STRING, 1, ignored ? Tr(TextId::MenuRestore) : Tr(TextId::MenuIgnore));
		const POINT point = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
		const int command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, point.x, point.y, 0,
			hwnd, nullptr);
		DestroyMenu(menu);
		if (command == 1)
			self->OnIgnoreSelected(folder, !ignored);
		else if (command == 2 && !releaseUrl.empty())
			ShellExecuteW(hwnd, L"open", releaseUrl.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
		return 0;
	}

	case WM_CLOSE: {
		if (!self)
			break;
		std::vector<UpdateItem> items;
		UpdateState state;
		self->updater.Snapshot(items, state);
		if (state.busy) {
			if (MessageBoxW(hwnd, Tr(TextId::ConfirmCloseWhileBusy), Tr(TextId::AppTitle),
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
		if (message == kCheckReportMessage) {
			if (self && !self->closing)
				self->ShowReport();
			return 0;
		}
		if (message == kUpdaterNotifyMessage) {
			if (self && !self->closing)
				self->Refresh();
			return 0;
		}
		break;
	}

	return DefWindowProcW(hwnd, message, wParam, lParam);
}
