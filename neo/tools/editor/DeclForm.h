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

#include <QtCore/QHash>
#include <QtCore/QPointer>
#include <QtCore/QSet>
#include <QtWidgets/QWidget>

#include <functional>
#include <vector>

#include "tools/editor/DeclDocument.h"
#include "tools/editor/ValueEdit.h"

class QAction;
class QFormLayout;
class QLineEdit;
class QMenu;
class QPainter;
class QScrollArea;
class QToolButton;
class idPropertyForm;
class idPropertyLabel;

/*
===============================================================================

	A form for the keys and blocks of a decl. It's made from the fields that the
	engine has for the type, so it works for every type, also for those that a
	project adds.

	Values that aren't in the decl show the default, or what an entityDef inherits.
	Changing one adds the key, and reverting it removes the key.

	What an entityDef inherits and its class are above the form, with the name of the
	decl. The user's favorites come first, then the properties of each class.

	A list has its items below it. Only one block of the decl is shown at a time, and
	whoever has the form decides which one.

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

							// These keys aren't in the form, because something else edits them. Set it before the first Update
	QStringList				hiddenKeys;
							// comes after the last property and scrolls with them. The form owns it
	void					SetFooter( QWidget *widget );
							// the names of the classes that the properties are from
	bool					showGroups;
							// for something that isn't a decl
	void					SetSearchHint( const QString &hint );

							// the name of a property for the user: source_radius is Source Radius
	static QString			DisplayName( const QString &key );
							// the rows above the form, which only fit while it can be seen
	void					ShowHeader( bool show );

							// call this when the text has changed. Keeps the controls if they still fit
	void					Update();
							// shows another block of the decl
	void					SetBlock( const blockPath_t &path );
							// the types of blocks that can be inside one
	QStringList				BlockTypes( const blockPath_t &path ) const;
							// the clipboard is the same for properties and blocks
	void					CopyBlocks( const QList<blockPath_t> &paths ) const;
	void					PasteInto( const blockPath_t &here );
	static bool				CanPaste();
							// for questions before something is removed
	std::function<bool( const QString &question )>	ask;
							// says why something isn't possible
	std::function<void( const QString &message )>	tell;

	// For the self test. A property inside a block is "stage[0].time", and an item of a list "target[1]".
	// The number is for keys that are there several times
	idValueEdit *			FindEdit( const QString &key, int number = 0 ) const;
	bool					IsSet( const QString &key ) const;
	int						NumVisible() const;
	void					Reset( const QString &key );
							// clicks an entry in the menu of a property
	bool					ClickMenu( const QString &key, const QString &entry );
							// all properties from the top to the bottom, without the ones that are hidden
	QStringList				VisibleKeys() const;
							// the numbers of items in a list
	void					SelectItems( const QString &list, const QList<int> &items );
	void					MoveItems( const QString &list, const QList<int> &items, int before );
	void					SetCount( const QString &list, int count );
							// for what is dragged with the mouse
	idPropertyLabel *		FindLabel( const QString &key ) const;
							// moves the mouse there and returns the button to remove it, or NULL if it has none
	QToolButton *			Hover( const QString &key );
							// copies these properties, or pastes to where one is
	void					Copy( const QStringList &keys );
	void					Paste( const QString &key );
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
		rowKind_t			kind = ROW_VALUE;
		fieldInfo_t			field = fieldInfo_t();
		QString				key;
		QString				path;				// what it's called in the whole decl
		QString				name;				// what the user sees, if it isn't made from the key
		blockPath_t			block;				// where the value is
		int					index = -1;			// of the value in the block, -1 if it isn't there
		int					group = 0;
		int					parent = -1;		// the row of the list that it's in
		int					depth = 0;
		bool				known = true;		// a field describes it
		idValueEdit *		edit = NULL;
		idPropertyLabel *	label = NULL;
		idPropertyLabel *	mark = NULL;		// has the heart, if it isn't the label
		QToolButton *		button = NULL;
		QToolButton *		count = NULL;
		QWidget *			line = NULL;

		bool				IsHead() const { return kind == ROW_ADD; }
		bool				IsItem() const { return kind == ROW_LIST; }
	} row_t;

	typedef struct rowTree_s {
		row_t				row;
		std::vector<rowTree_s>	children;
	} rowTree_t;

	typedef struct group_s {
		QString				name;
		idPropertyLabel *	title;
		QWidget *			space;
	} group_t;

	QString					searchHint;
	idDeclDocument &		document;
	idAssetPicker *			picker;
	blockPath_t				blockPath;
	QList<row_t>			rows;				// from the top to the bottom, with everything in a row right after it
	QList<group_t>			groups;
	QScrollArea *			scroll;
	idPropertyForm *		form;
	QFormLayout *			header;
	bool					headerVisible;
	bool					rebuild;
	QSet<QString>			folded;				// groups and lists
	static QSet<QString>	lastFolded;			// the same in the next decl
	int						selected;			// a row, or -1
	QSet<int>				selection;			// with all other items of the list that are selected
	int						dropPlace;			// where a dragged item goes, or -1
	int						dropLine;			// the same as a position on the page
	QPointer<QWidget>		page;
	QPointer<QWidget>		footer;
	QPointer<QToolButton>	removeButton;		// beside the selected row, for items of a list
	QPointer<QToolButton>	hoverButton;		// the same beside the row under the mouse
	int						hoverLine;			// the mouse as a position on the page, or -1

	void					FindRows( QList<row_t> &newRows, QList<group_t> &newGroups ) const;
	void					FindBlockRows( std::vector<rowTree_t> &found, QList<group_t> &newGroups ) const;
	QString					BlockPrefix() const;
	void					ArrangeRows( std::vector<rowTree_t> &found, QList<group_t> &newGroups ) const;
	void					AppendRows( const std::vector<rowTree_t> &found, int parent, int depth, int group, QList<row_t> &newRows ) const;
	void					CreateControls();
	void					CreateRow( int index );
	void					UpdateValues();
	bool					IsFiltering() const;
	void					Filter();
	bool					IsOpen( const row_t &row ) const;
	void					Toggle( int rowIndex );
	void					Edited( int rowIndex, const QString &value );
	void					ButtonClicked( int rowIndex );
	void					FillMenu( int rowIndex, QMenu &menu );
	void					SetFolded( const QString &name, bool fold );
	void					ChangeOptions();
	void					ExpandChanges();
	void					FoldAll( bool fold );
	void					SelectRow( int rowIndex );
	void					UpdateMarker();
	QToolButton *			CreateRemoveButton();
	bool					PlaceRemoveButton( QToolButton *button, int rowIndex );
	void					UpdateHover();
	QRect					RowArea( int rowIndex ) const;
	void					PaintPage( QPainter &painter );

	void					CopyRows( const QList<int> &copied );
	QList<int>				RowsFor( int rowIndex ) const;
	QString					FreeKey( const blockPath_t &path, const QString &listKey ) const;
	void					ChangeParent( const row_t &row, const QString &value );

	// lists. An item is its number in the list
	int						FindRow( const QString &key ) const;
	QList<int>				ItemRows( int head ) const;
	QList<int>				ItemsFor( int rowIndex ) const;
	bool					CanReorder( int head ) const;
	void					AddItem( int head );
	void					InsertItem( int head, int before );
	void					DuplicateItems( int head, const QList<int> &items );
	void					RemoveItems( int head, const QList<int> &items );
	void					MoveItems( int head, const QList<int> &items, int before );
	void					ChangeCount( int head, int count );
	void					AskCount( int head );
	void					Drag( int rowIndex, const QPoint &position );
	void					Drop( int rowIndex, const QPoint &position );
	virtual bool			eventFilter( QObject *object, QEvent *event ) override;
	QString					FavoriteId( const row_t &row ) const { return document.Asset().type + ' ' + row.key; }
	bool					IsHeader( const row_t &row ) const { return groups[ row.group ].name == HEADER_GROUP; }
	void					AddKey( const QString &key );
	QString					RowId( const row_t &row ) const;
							// lists are folded in every decl of the type, no matter which block they are in
	QString					FoldName( const row_t &row ) const;
};

#endif /* !__DECLFORM_H__ */
