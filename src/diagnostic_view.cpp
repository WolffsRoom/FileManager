#include "diagnostic_view.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <new>

#include "common.h"
#include "dialog.h"
#include "settings.h"
#include "text_input.h"

using namespace paf;

namespace
{
	void SetText(ui::Widget *widget, const char *text)
	{
		paf::wstring wide;
		common::Utf8ToUtf16(text, &wide);
		widget->SetString(wide);
	}

	void SetText(ui::Widget *widget, uint32_t id)
	{
		paf::wstring wide(g_appPlugin->GetString(id));
		widget->SetString(wide);
	}

	void AddDetail(paf::wstring &output, uint32_t id, const char *value)
	{
		paf::wstring wide;
		common::Utf8ToUtf16(value, &wide);
		output += g_appPlugin->GetString(id);
		output += L"    ";
		output += wide;
		output += L"\n";
	}

	uint32_t CauseMessage(uint32_t cause)
	{
		switch (cause)
		{
		case 0x30002: return msg_diag_undefined_instruction;
		case 0x30003: return msg_diag_prefetch_abort;
		case 0x30004: return msg_diag_data_abort;
		case 0x60080: return msg_diag_division;
		default: return msg_diag_unknown_cause;
		}
	}
}

bool DiagnosticView::IsDump(const char *path)
{
	const char *ext = strrchr(path, '.');
	return ext && strcasecmp(ext, ".psp2dmp") == 0;
}

void DiagnosticView::Open(ui::Widget *parent, const char *path, bool dump)
{
	if (dump)
	{
		VitaDump report;
		if (vitaDumpRead(path, &report) != 0)
		{
			dialog::OpenOk(g_appPlugin, g_appPlugin->GetString(msg_diag_dump),
				g_appPlugin->GetString(msg_diag_invalid_dump));
			return;
		}
		new DiagnosticView(parent, path, -1, 0, &report);
		return;
	}

	const SceUID file = sceIoOpen(path, SCE_O_RDONLY, 0);
	if (file < 0)
	{
		dialog::OpenError(g_appPlugin, file);
		return;
	}
	const SceOff size = sceIoLseek(file, 0, SCE_SEEK_END);
	if (size < 0)
	{
		sceIoClose(file);
		dialog::OpenError(g_appPlugin, static_cast<int32_t>(size));
		return;
	}
	if (!new (std::nothrow) DiagnosticView(parent, path, file, size, NULL))
	{
		sceIoClose(file);
		dialog::OpenError(g_appPlugin, SCE_ERROR_ERRNO_ENOMEM);
	}
}

DiagnosticView::DiagnosticView(ui::Widget *parent, const char *path, SceUID file, uint64_t size,
	const VitaDump *dump) :
	m_parent(parent), m_file(file), m_size(size), m_offset(0), m_closing(false)
{
	Plugin::PageOpenParam param;
	param.overwrite_draw_priority = 8;
	param.graphics_flag = 0x80;
	m_root = g_appPlugin->PageOpen(page_diagnostic_view, param);
	m_parent->SetActivate(false);
	theme::ApplyBackground(m_root->FindChild(plane_bg_page_diagnostic_view));

	const char *name = strrchr(path, '/');
	if (!name) name = strrchr(path, ':');
	SetText(m_root->FindChild(text_top), name ? name + 1 : path);

	ui::Widget *back = m_root->FindChild(button_back_page_diagnostic_view);
	back->SetKeycode(inputdevice::pad::Data::PAD_ESCAPE);
	back->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t, ui::Handler *, ui::Event *, void *data)
	{
		static_cast<DiagnosticView *>(data)->Close();
	}, this);

	ui::Widget *previous = m_root->FindChild(button_prev_page_diagnostic_view);
	ui::Widget *next = m_root->FindChild(button_next_page_diagnostic_view);
	ui::Widget *jump = m_root->FindChild(button_jump_page_diagnostic_view);
	if (dump)
	{
		SetText(m_root->FindChild(text_heading_page_diagnostic_view), msg_diag_dump);
		previous->Hide(common::transition::Type_Reset);
		next->Hide(common::transition::Type_Reset);
		jump->Hide(common::transition::Type_Reset);
		DrawDump(*dump);
		return;
	}

	SetText(m_root->FindChild(text_heading_page_diagnostic_view), msg_diag_hex);
	SetText(previous, msg_diag_previous);
	SetText(next, msg_diag_next);
	SetText(jump, msg_diag_jump);
	previous->SetKeycode(inputdevice::pad::Data::PAD_L);
	next->SetKeycode(inputdevice::pad::Data::PAD_R);
	jump->SetKeycode(inputdevice::pad::Data::PAD_MENU);
	previous->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t, ui::Handler *, ui::Event *, void *data)
	{
		static_cast<DiagnosticView *>(data)->Step(false);
	}, this);
	next->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t, ui::Handler *, ui::Event *, void *data)
	{
		static_cast<DiagnosticView *>(data)->Step(true);
	}, this);
	jump->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t, ui::Handler *, ui::Event *, void *data)
	{
		static_cast<DiagnosticView *>(data)->Jump();
	}, this);

	ui::Widget *body = m_root->FindChild(plane_hex_page_diagnostic_view);
	m_columns[0] = body->FindChild(text_offset_page_diagnostic_view);
	m_columns[BytesPerRow + 1] = body->FindChild(text_ascii_page_diagnostic_view);
	for (int column = 0; column < BytesPerRow; ++column)
	{
		Plugin::TemplateOpenParam templateParam;
		g_appPlugin->TemplateOpen(body, template_diagnostic_byte_column, templateParam);
		ui::Widget *widget = body->GetChild(body->GetChildrenNum() - 1);
		widget->SetPos(-318.0f + 34.0f * column, 0.0f, 0.0f);
		m_columns[column + 1] = widget;
	}
	ReadPage();
}

DiagnosticView::~DiagnosticView()
{
	if (m_file >= 0) sceIoClose(m_file);
	Plugin::PageCloseParam param;
	param.fade = true;
	param.fade_time_ms = 200.0f;
	g_appPlugin->PageClose(page_diagnostic_view, param);
	m_parent->SetActivate(true);
}

void DiagnosticView::Close()
{
	if (m_closing) return;
	m_closing = true;
	m_root->SetActivate(false);
	DeferDelete(this);
}

void DiagnosticView::Step(bool forward)
{
	if (m_closing) return;
	const uint64_t lastRow = m_size ? (m_size - 1) / BytesPerRow * BytesPerRow : 0;
	if (forward && lastRow - m_offset >= BytesPerPage)
		m_offset += BytesPerPage;
	else if (!forward && m_offset)
		m_offset = m_offset >= BytesPerPage ? m_offset - BytesPerPage : 0;
	else
		return;
	ReadPage();
}

void DiagnosticView::ReadPage()
{
	uint8_t bytes[BytesPerPage];
	const SceOff pos = sceIoLseek(m_file, m_offset, SCE_SEEK_SET);
	const int read = pos < 0 ? static_cast<int>(pos) : sceIoRead(m_file, bytes, sizeof(bytes));
	if (read < 0)
	{
		dialog::OpenError(g_appPlugin, read);
		return;
	}

	char lines[BytesPerRow + 2][Rows * 18 + 1] = {{0}};
	size_t lengths[BytesPerRow + 2] = {0};
	for (int row = 0; row * BytesPerRow < read; ++row)
	{
		char offset[17];
		snprintf(offset, sizeof(offset), "%08llX", static_cast<unsigned long long>(m_offset + row * BytesPerRow));
		const size_t offsetLength = strlen(offset);
		memcpy(lines[0] + lengths[0], offset, offsetLength);
		lengths[0] += offsetLength;
		lines[0][lengths[0]++] = '\n';
		for (int column = 0; column < BytesPerRow && row * BytesPerRow + column < read; ++column)
		{
			const uint8_t value = bytes[row * BytesPerRow + column];
			const int idx = column + 1;
			static const char digits[] = "0123456789ABCDEF";
			lines[idx][lengths[idx]++] = digits[value >> 4];
			lines[idx][lengths[idx]++] = digits[value & 0x0F];
			lines[idx][lengths[idx]++] = '\n';
			lines[BytesPerRow + 1][lengths[BytesPerRow + 1]++] = value >= 32 && value <= 126 ? value : '.';
		}
		lines[BytesPerRow + 1][lengths[BytesPerRow + 1]++] = '\n';
	}
	for (int i = 0; i < BytesPerRow + 2; ++i)
	{
		if (lengths[i]) lines[i][lengths[i] - 1] = '\0';
		SetText(m_columns[i], lines[i]);
	}
	if (read == 0)
		SetText(m_root->FindChild(text_status_page_diagnostic_view), msg_diag_empty);
	else
	{
		char status[72];
		snprintf(status, sizeof(status), "%08llX–%08llX  /  %08llX",
			static_cast<unsigned long long>(m_offset), static_cast<unsigned long long>(m_offset + read - 1),
			static_cast<unsigned long long>(m_size));
		SetText(m_root->FindChild(text_status_page_diagnostic_view), status);
	}
}

void DiagnosticView::Jump()
{
	if (m_closing || !m_size) return;
	char offset[17];
	snprintf(offset, sizeof(offset), "%llX", static_cast<unsigned long long>(m_offset));
	paf::wstring initial;
	common::Utf8ToUtf16(offset, &initial);
	new TextInput(m_root, g_appPlugin->GetString(msg_diag_jump_title), initial,
	[](const paf::wstring &input, void *data)
	{
		if (input.empty()) return;
		DiagnosticView *view = static_cast<DiagnosticView *>(data);
		paf::string text;
		common::Utf16ToUtf8(input, &text);
		const char *number = text.c_str();
		if (number[0] == '0' && (number[1] == 'x' || number[1] == 'X')) number += 2;
		char *end;
		const uint64_t offset = strtoull(number, &end, 16);
		if (!*number || strspn(number, "0123456789ABCDEFabcdef") != strlen(number) ||
			*end || offset >= view->m_size)
		{
			dialog::OpenOk(g_appPlugin, g_appPlugin->GetString(msg_diag_jump_title),
				g_appPlugin->GetString(msg_diag_bad_offset));
			return;
		}
		view->m_offset = offset / BytesPerRow * BytesPerRow;
		view->ReadPage();
	}, this);
}

void DiagnosticView::DrawDump(const VitaDump &dump)
{
	char line[80];
	paf::wstring report;
	paf::string cause;
	common::Utf16ToUtf8(paf::wstring(g_appPlugin->GetString(CauseMessage(dump.cause))), &cause);
	snprintf(line, sizeof(line), "%s (0x%08X)", cause.c_str(), dump.cause);
	AddDetail(report, msg_diag_cause, line);
	snprintf(line, sizeof(line), "%s (0x%08X)", dump.thread, dump.threadId);
	AddDetail(report, msg_diag_thread, line);
	snprintf(line, sizeof(line), "0x%08X", dump.pc);
	AddDetail(report, msg_diag_pc, line);
	if (*dump.module)
	{
		snprintf(line, sizeof(line), "%s + 0x%08X", dump.module, dump.moduleOffset);
		AddDetail(report, msg_diag_module, line);
	}
	if (dump.hasRegisters)
	{
		snprintf(line, sizeof(line), "0x%08X", dump.faultAddress);
		AddDetail(report, msg_diag_fault, line);
		report += L"\n";
		for (int reg = 0; reg < 16; reg += 4)
		{
			snprintf(line, sizeof(line), "R%-2d %08X   R%-2d %08X   R%-2d %08X   R%-2d %08X",
				reg, dump.registers[reg], reg + 1, dump.registers[reg + 1],
				reg + 2, dump.registers[reg + 2], reg + 3, dump.registers[reg + 3]);
			paf::wstring wide;
			common::Utf8ToUtf16(line, &wide);
			report += wide;
			report += L"\n";
		}
	}
	m_root->FindChild(text_dump_page_diagnostic_view)->SetString(report);
}
