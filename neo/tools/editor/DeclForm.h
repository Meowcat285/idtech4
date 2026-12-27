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

#ifndef __DECLFORM_H__
#define __DECLFORM_H__

#include <QtWidgets/QWidget>

#include "tools/editor/DeclDocument.h"
#include "tools/editor/ValueEdit.h"

class QLineEdit;
class QScrollArea;
class QToolButton;
class idPropertyForm;
class idPropertyLabel;

/*
===============================================================================

	A form for the keys of one block of a decl. It's made from the fields that the
	engine has for the type, so it works for every type, also for those that a
	project adds.

	Values that aren't in the decl show the default, or what an entityDef inherits.
	Changing one adds the key, and resetting it removes the key.

===============================================================================
*/

class idDeclForm : public QWidget {
public:
							idDeclForm( idDeclDocument &declDocument, idAssetPicker *assetPicker );

							// the block that it shows
	void					SetBlock( const blockPath_t &path );
							// call this when the text has changed. Keeps the controls if they still fit
	void					Update();
							// types of blocks that can be in this one
	const QStringList &		BlockTypes() const { return blockTypes; }

	// for the self test. The number is for lists
	idValueEdit *			FindEdit( const QString &key, int number = 0 ) const;
	bool					IsSet( const QString &key ) const;
	int						NumVisible() const;
	void					Reset( const QString &key );
	QLineEdit *				search;
	QToolButton *			changedButton;

private:
	typedef enum {
		ROW_VALUE,				// a key that can only be there once
		ROW_LIST,				// one of several with the same field
		ROW_ADD					// adds another one to a list
	} rowKind_t;

	typedef struct row_s {
		rowKind_t			kind;
		fieldInfo_t			field;
		QString				key;
		int					index;				// of the value in the block, -1 if it isn't there
		idValueEdit *		edit;
		idPropertyLabel *	label;
		QToolButton *		button;
		QWidget *			line;
		int					group;
	} row_t;

	typedef struct group_s {
		QString				name;
		QWidget *			title;
	} group_t;

	idDeclDocument &		document;
	idAssetPicker *			picker;
	blockPath_t				path;
	QList<row_t>			rows;
	QList<group_t>			groups;
	QStringList				blockTypes;
	QScrollArea *			scroll;
	idPropertyForm *		form;

	void					FindRows( QList<row_t> &newRows, QList<group_t> &newGroups );
	void					CreateControls();
	void					CreateRow( int index );
	void					UpdateValues();
	void					Filter();
	void					Edited( int rowIndex, const QString &value );
	void					ButtonClicked( int rowIndex );
	void					AddKey( const QString &key );
	QString					RowId( const row_t &row ) const;
};

#endif /* !__DECLFORM_H__ */
