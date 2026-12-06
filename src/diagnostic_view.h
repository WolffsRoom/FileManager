#ifndef FM_DIAGNOSTIC_VIEW_H
#define FM_DIAGNOSTIC_VIEW_H

#include <sdk_compat.h>
#include <paf.h>

#include "core/vita_dump.h"

class DiagnosticView
{
public:
	static bool IsDump(const char *path);
	static void Open(paf::ui::Widget *parent, const char *path, bool dump);
	~DiagnosticView();

private:
	enum { BytesPerRow = 16, Rows = 12, BytesPerPage = BytesPerRow * Rows };

	DiagnosticView(paf::ui::Widget *parent, const char *path, SceUID file, uint64_t size,
		const VitaDump *dump);
	void Close();
	void Step(bool forward);
	void ReadPage();
	void Jump();
	void DrawDump(const VitaDump &dump);

	paf::ui::Widget *m_parent;
	paf::ui::Scene *m_root;
	SceUID m_file;
	uint64_t m_size;
	uint64_t m_offset;
	paf::ui::Widget *m_columns[BytesPerRow + 2];
	bool m_closing;
};

#endif
