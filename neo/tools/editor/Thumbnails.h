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

#ifndef __THUMBNAILS_H__
#define __THUMBNAILS_H__

#include <QtCore/QHash>
#include <QtCore/QList>
#include <QtCore/QTimer>
#include <QtGui/QIcon>
#include <QtGui/QImage>

#include <functional>

#include "tools/editor/AssetList.h"

/*
===============================================================================

	Pictures of assets. Images and materials show what they look like, everything
	else has a card with its type. They load one after the other while the editor
	has nothing else to do, so a big folder doesn't stop it.

===============================================================================
*/

const int THUMBNAIL_SIZE	= 256;

class idThumbnails {
public:
							idThumbnails();

							// returns the card of the type until the picture is loaded
	QIcon					Get( const asset_t &asset );
	static QIcon			Folder();
							// call this when files changed
	void					Clear();

							// returns an empty image if the asset has no picture
	static QImage			LoadPicture( const asset_t &asset );

							// some pictures were loaded
	std::function<void()>	onLoaded;

private:
	QHash<QString, QIcon>	pictures;			// by the key of the asset, empty if it has none
	QHash<QString, QIcon>	cards;				// by type
	QList<asset_t>			queue;
	QTimer					timer;

	QIcon					Card( const asset_t &asset );
	void					LoadNext();
};

#endif /* !__THUMBNAILS_H__ */
