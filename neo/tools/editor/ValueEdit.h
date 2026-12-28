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

#ifndef __VALUEEDIT_H__
#define __VALUEEDIT_H__

#include <QtCore/QStringList>
#include <QtWidgets/QWidget>

#include <functional>

#include "tools/editor/EditorEngine.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QMenu;
class QToolButton;
class idClassBox;
class idFlagsBox;

/*
===============================================================================

	The control for one value. Which one it is depends on the type of the field:
	a checkbox, a list of choices or flags, three numbers, or a text with buttons that take
	the asset that is selected in the asset browser and that show the one in it.

===============================================================================
*/

// a copy of an editorField_t
typedef struct fieldInfo_s {
	QString					name;
	editorFieldType_t		type;
	QString					defaultValue;
	QString					description;
	QStringList				options;
	float					valueMin;
	float					valueMax;
	bool					isList;
	QString					source;
} fieldInfo_t;

// what the fields need from the rest of the editor
class idAssetPicker {
public:
	virtual					~idAssetPicker() {}

							// the value for the asset that is selected in the browser, or an empty text if it doesn't fit
	virtual QString			PickAsset( const fieldInfo_t &field ) = 0;
							// the same for an asset that is dragged there
	virtual QString			ValueForAsset( const fieldInfo_t &field, const QString &assetKey ) = 0;
	virtual void			ShowAsset( const fieldInfo_t &field, const QString &value ) = 0;
							// the user chooses one of all that fit. Returns an empty text if they don't
	virtual QString			ChooseAsset( const fieldInfo_t &field, const QString &value ) = 0;
							// opens it in the decl editor
	virtual void			EditAsset( const fieldInfo_t &field, const QString &value ) = 0;
	virtual void			ShowAssetFile( const fieldInfo_t &field, const QString &value ) = 0;
							// names of all values that fit, for completing what is typed
	virtual QStringList		AssetNames( const fieldInfo_t &field ) = 0;

							// in a level, the user can click on the entity for a key. The name is what the key needs
	virtual bool			CanPickEntity() const { return false; }
	virtual void			PickEntity( const std::function<void( const QString &name )> & ) {}
};

class QMimeData;

class idValueEdit : public QWidget {
public:
							idValueEdit( const fieldInfo_t &fieldInfo, idAssetPicker *assetPicker );

	void					SetValue( const QString &newValue );
	const QString &			Value() const { return value; }
							// for a value that isn't the default or the inherited one
	void					SetModified( bool isModified );
							// an asset that can be picked and shown in the browser
	bool					IsAsset() const { return picker && ( field.type == EDITFIELD_DECL || field.type == EDITFIELD_MODEL || field.type == EDITFIELD_FILE ); }
	void					ApplyFromBrowser();
	void					Toggle();
							// for the tooltip
	static QString			TypeName( const fieldInfo_t &field );

							// the user has changed the value
	std::function<void( const QString &value )>	onEdited;
							// adds entries for the property to the menu of a text field
	std::function<void( QMenu &menu )>	onMenu;
							// one of its controls has the focus now
	std::function<void()>	onFocus;

	// for the self test: types a value and leaves the field
	void					Enter( const QString &newValue );
	idClassBox *			ClassBox() const { return classBox; }
	idFlagsBox *			FlagsBox() const { return flagsBox; }

protected:
	virtual bool			eventFilter( QObject *object, QEvent *event ) override;
	virtual void			dragEnterEvent( QDragEnterEvent *event ) override;
	virtual void			dragLeaveEvent( QDragLeaveEvent *event ) override;
	virtual void			dropEvent( QDropEvent *event ) override;

private:
	fieldInfo_t				field;
	idAssetPicker *			picker;
	QString					value;
	QCheckBox *				check;
	QComboBox *				combo;
	idClassBox *			classBox;
	idFlagsBox *			flagsBox;
	QLineEdit *				text;
	QLineEdit *				numbers[3];
	QLabel *				axes[3];
	bool					modified;
	bool					dropping;			// an asset that fits is over it
	QToolButton *			colorButton;
	QToolButton *			clearButton;
	QToolButton *			showButton;
	QToolButton *			editButton;

	QLineEdit *				CreateLineEdit();
	void					Edit( const QString &newValue );
	void					UpdateColor();
	QString					DroppedValue( const QMimeData *data ) const;
	void					UpdateValid();
	void					ChooseColor();
	void					CreateCompleter();
	static bool				SplitNumbers( const QString &text, QStringList &parts );
};

#endif /* !__VALUEEDIT_H__ */
