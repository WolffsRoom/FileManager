#ifndef _FM_INFO_MENU_H_
#define _FM_INFO_MENU_H_

#include <sdk_compat.h>
#include <paf.h>

#include "core/fs.h"

/**
 * Information panel for a file, and the install prompt for VPKs: a picture on the
 * left (image preview, or the app's round bubble for a VPK) and details beside it.
 */
class InfoMenu
{
public:

	enum Mode
	{
		Mode_Info,
		Mode_Install,  // asks "Install this content?", Install / Cancel
		Mode_Archive,  // asks whether the archive should be extracted here
		Mode_Installed // "Installation complete", OK / Run
	};

	typedef void (*ResultCallback)(bool accepted, void *userdata);
	typedef void (*InstallTitleCallback)(const paf::string &title, void *userdata);
	struct IconOrigin { float x, y, scale; };

	InfoMenu(paf::ui::Widget *parentRoot, Mode mode, const paf::string &path, const fs::Entry *entry,
		ResultCallback cb, void *userdata, const IconOrigin *origin = NULL, const char *installedName = NULL);
	const paf::string &GetInstallTitleId() const { return m_installTitleId; }
	void SetInstallTitleCallback(InstallTitleCallback callback) { m_installTitleCb = callback; }
	~InfoMenu();
	void SetArchiveBrowseCallback(ResultCallback callback) { m_archiveBrowse = callback; }

private:

	void Close(bool accepted);
	void AddLine(const char *text);
	void ShowPicture(void *png, uint32_t size);
	void EditInstallTitle();
	static void AnimatePicture(void *userdata);

	paf::ui::Widget *m_parentRoot;
	paf::ui::Scene *m_root;
	paf::ui::Widget *m_picture;
	paf::ui::Widget *m_flightPicture;
	paf::string m_text;
	ResultCallback m_cb;
	ResultCallback m_archiveBrowse = NULL;
	void *m_userdata;
	bool m_accepted;
	bool m_installBlocked;
	bool m_closing = false;
	bool m_editingTitle = false;
	InstallTitleCallback m_installTitleCb = NULL;
	paf::string m_displayTitle;
	paf::string m_installTitleId;
	paf::string m_customTitle;
	uint64_t m_pictureStart = 0;
	bool m_spinPicture = false;
	IconOrigin m_pictureOrigin = { -370.0f, 75.0f, 0.40f };
};

#endif
