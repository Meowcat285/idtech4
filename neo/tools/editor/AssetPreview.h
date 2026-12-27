/*
===========================================================================

Doom 3 GPL Source Code
Copyright (C) 1999-2011 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 GPL Source Code ("Doom 3 Source Code").

Doom 3 Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Doom 3 Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Doom 3 Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Doom 3 Source Code is also subject to certain additional terms. You should have received a copy of these additional terms immediately following the terms and conditions of the GNU General Public License which accompanied the Doom 3 Source Code.  If not, please request a copy in writing from id Software at the address below.

If you have questions concerning this license or the applicable additional terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite 120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#ifndef __ASSETPREVIEW_H__
#define __ASSETPREVIEW_H__

#include <QtGui/QImage>
#include <QtWidgets/QWidget>

#include "tools/editor/AssetList.h"

class QLabel;
class QPlainTextEdit;

/*
===============================================================================

	Shows the asset that is selected in the asset browser: its picture, its text
	and where it comes from.

===============================================================================
*/

class idAssetPreview : public QWidget {
public:
							idAssetPreview();

							// NULL shows nothing
	void					Show( const asset_t *asset );

	// for the self test
	QPlainTextEdit *		text;
	const QImage &			Picture() const { return image; }

protected:
	virtual void			resizeEvent( QResizeEvent *event ) override;

private:
	QLabel *				title;
	QLabel *				details;
	QLabel *				picture;
	QImage					image;
	QString					shown;				// what is shown now, and since when it hasn't changed

	void					UpdatePicture();
	void					ShowText( const asset_t &asset );
};

#endif /* !__ASSETPREVIEW_H__ */
