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

#include <QtCore/QPointer>
#include <QtCore/QSet>
#include <QtWidgets/QWidget>

#include <functional>

#include "tools/editor/DeclDocument.h"
#include "tools/editor/ValueEdit.h"

class QAction;
class QFormLayout;
class QLineEdit;
class QMenu;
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
	Changing one adds the key, and reverting it removes the key.

	What an entityDef inherits and its class are above the form, with the name of the
	decl. The user's favorites come first, then the properties of each class.

===============================================================================
*/

// the same for all forms, and kept for the next time
typedef struct declFormOptions_s {
	bool					sortByName;
	bool					showKeys;			// the names as they are in the text
	bool					showSetup;			// keys for the editor, like the size of the box that stands for an entity
	bool					expandChanges;		// unfolds what a decl sets itself when it's opened
	int						fontSize;			// in percent
	QStringList				favorites;			// "type key"
} declFormOptions_t;

class idDeclForm : public QWidget {
public:
							// adds rows to the end of the header
							idDeclForm( idDeclDocument &declDocument, idAssetPicker *assetPicker, QFormLayout *header );

	static declFormOptions_t options;
	static void				LoadOptions();
	static void				SaveOptions();
							// the options were changed here, so all forms have to be made again
	std::function<void()>	onOptions;
							// another property was selected. The key is empty if it's none
	std::function<void( const QString &key, const QString &path )>	onSelect;
	void					Rebuild();

							// the name of a property for the user: light_radius is Light Radius
	static QString			DisplayName( const QString &key );
							// the rows above the form, which only fit while it can be seen
	void					ShowHeader( bool show );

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
							// clicks an entry in the menu of a property
	bool					ClickMenu( const QString &key, const QString &entry );
							// all properties from the top to the bottom, without the ones that are hidden
	QStringList				VisibleKeys() const;
	void					Select( const QString &key );
	void					Fold( const QString &name );
	QLineEdit *				search;
	QToolButton *			menuButton;
	QAction *				changedAction;
	QAction *				favoritesAction;
	QAction *				declarationAction;
	QAction *				sortAction;
	QAction *				expandAction;
	QAction *				keysAction;
	QAction *				setupAction;

private:
	static const char *		HEADER_GROUP;
	static const char *		FAVORITES_GROUP;
	static const char *		OTHER_GROUP;
	static const char *		SETUP_GROUP;

	typedef enum {
		ROW_VALUE,				// a key that can only be there once
		ROW_LIST,				// one of several with the same field
		ROW_ADD					// the name of a list, which adds another one to it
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
		bool				inList;				// below a ROW_ADD
		bool				known;				// a field describes it
		idPropertyLabel *	mark;				// has the heart, if it isn't the label
		QToolButton *		count;
	} row_t;

	typedef struct group_s {
		QString				name;
		idPropertyLabel *	title;
		QWidget *			space;
	} group_t;

	idDeclDocument &		document;
	idAssetPicker *			picker;
	blockPath_t				path;
	QList<row_t>			rows;
	QList<group_t>			groups;
	QStringList				blockTypes;
	QScrollArea *			scroll;
	idPropertyForm *		form;
	QFormLayout *			header;
	bool					headerVisible;
	bool					rebuild;
	QSet<QString>			folded;				// groups and lists
	static QSet<QString>	lastFolded;			// the same in the next decl
	int						selected;			// a row, or -1
	int						hovered;			// the row under the mouse, or -1
	QPointer<QWidget>		marker;				// the color behind the row under the mouse, or the selected one
	QPointer<QToolButton>	removeButton;		// beside the marker, for items of a list

	void					FindRows( QList<row_t> &newRows, QList<group_t> &newGroups );
	void					CreateControls();
	void					CreateRow( int index );
	void					UpdateValues();
	void					Filter();
	void					Edited( int rowIndex, const QString &value );
	void					ButtonClicked( int rowIndex );
	void					ArrangeRows( QList<row_t> &newRows, QList<group_t> &newGroups ) const;
	void					FillMenu( int rowIndex, QMenu &menu );
	void					SetFolded( const QString &name, bool fold );
	void					ChangeOptions();
	void					ExpandChanges();
	void					FoldAll( bool fold );
	void					SelectRow( int rowIndex );
	void					UpdateMarker();
	virtual bool			eventFilter( QObject *object, QEvent *event ) override;
	QString					FavoriteId( const row_t &row ) const { return document.Asset().type + ' ' + row.key; }
	bool					IsHeader( const row_t &row ) const { return groups[ row.group ].name == HEADER_GROUP; }
	void					AddKey( const QString &key );
	QString					RowId( const row_t &row ) const;
};

#endif /* !__DECLFORM_H__ */
