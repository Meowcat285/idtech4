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


#ifndef __LEVELPANEL_H__
#define __LEVELPANEL_H__

#include <QtCore/QHash>
#include <QtCore/QPointer>
#include <QtWidgets/QWidget>

#include "tools/editor/DeclForm.h"
#include "tools/editor/LevelEngine.h"
#include "tools/editor/PickBox.h"

class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLabel;
class QPushButton;
class QSpinBox;
class idLevelEditor;

/*
===============================================================================

	The assets for a level. The ones in the browser are those of the editor's
	window, and an entity can be picked in the views.

===============================================================================
*/

class idLevelPicker : public idAssetPicker {
public:
							idLevelPicker( idLevelEditor &levelEditor, idAssetPicker *assetPicker ) : editor( levelEditor ), picker( assetPicker ) {}

	virtual QString			PickAsset( const fieldInfo_t &field ) override { return FromFile( field, picker->PickAsset( field ) ); }
	virtual QString			ValueForAsset( const fieldInfo_t &field, const QString &assetKey ) override { return FromFile( field, picker->ValueForAsset( field, assetKey ) ); }
	virtual void			ShowAsset( const fieldInfo_t &field, const QString &value ) override { picker->ShowAsset( field, ToFile( field, value ) ); }
	virtual QString			ChooseAsset( const fieldInfo_t &field, const QString &value ) override { return FromFile( field, picker->ChooseAsset( field, ToFile( field, value ) ) ); }
	virtual void			EditAsset( const fieldInfo_t &field, const QString &value ) override { picker->EditAsset( field, ToFile( field, value ) ); }
	virtual void			ShowAssetFile( const fieldInfo_t &field, const QString &value ) override { picker->ShowAssetFile( field, ToFile( field, value ) ); }
	virtual QStringList		AssetNames( const fieldInfo_t &field ) override { return picker->AssetNames( field ); }
	virtual bool			CanPickEntity() const override { return true; }
	virtual void			PickEntity( const std::function<void( const QString &name )> &picked ) override;

private:
	idLevelEditor &			editor;
	idAssetPicker *			picker;

							// the source of a prefab is written without the extension
	static QString			FromFile( const fieldInfo_t &field, const QString &value );
	static QString			ToFile( const fieldInfo_t &field, const QString &value );
};

// the shapes of the create tool, which are classes in scripts
class idShapeBox : public idPickBox {
public:
	static QString			DisplayName( const QString &className );
	static bool				IsKnown( const QString &className );

	void					SetShape( const QString &name ) { className = name; SetName( DisplayName( name ) ); }
	const QString &			Shape() const { return className; }
							// the class for a name from the list
	static QString			FindClass( const QString &displayName );

protected:
	virtual idListPopup *	CreateList() override;

private:
	QString					className;
};

// the entityDefs that can be in a level
class idEntityDefBox : public idPickBox {
protected:
	virtual idListPopup *	CreateList() override;
};

/*
===============================================================================

	A form for a block of a level, made like the one for a decl. The text belongs to
	the level, so changes go to onEdit of the document.

===============================================================================
*/

class idLevelForm : public QWidget {
public:
							idLevelForm( const QString &type, idAssetPicker *picker, QUndoStack &steps );

	void					SetText( const QByteArray &text );

	idDeclDocument			document;
	idDeclForm *			form;

private:
	QFormLayout *			header;
};

/*
===============================================================================

	What the create tool makes, with the settings of its shape.

===============================================================================
*/

class idCreatePanel : public QWidget {
public:
							idCreatePanel( idLevelEditor &levelEditor, idAssetPicker *picker );

							// starts the tool with the last settings, or changes what it makes
	void					Apply();
							// after the box was changed in a view
	void					BoxChanged();
	void					SetKind( levelCreateKind_t kind );
	void					SetShape( const QString &className );
	void					SetEntity( const QString &entityDef );
	void					SetMaterial( const QString &material );
							// Turns the faces of the shape around. Returns false if it has no setting for that
	bool					ToggleInside();
	levelCreateKind_t		Kind() const;

	// for the self test
	QComboBox *				kindBox;
	idShapeBox *			shapeBox;
	idEntityDefBox *		entityBox;
	idValueEdit *			materialEdit;
	idLevelForm *			shapeForm;
	QPushButton *			createButton;
	QLabel *				help;

private:
	idLevelEditor &			editor;
	QFormLayout *			rows;
	QString					materials[2];		// of meshes and volumes
	QString					entityDef;
	QHash<QString, QByteArray>	shapeTexts;		// the last settings of each shape
	bool					takingSize;			// from the box

	void					ShapeEdited( const QByteArray &text );
	void					UpdateRows();
};

/*
===============================================================================

	The tools for corners, edges and faces, with their settings.

===============================================================================
*/

class idMeshPanel : public QWidget {
public:
	explicit				idMeshPanel( idLevelEditor &levelEditor );

							// only the tools for this mode can be used
	void					SetMode( selectMode_t mode );
	levelMeshToolSettings_t	Settings() const;

	// for the self test
	QPushButton *			buttons[NUM_MESHTOOLS];
	QPushButton *			deleteButton;
	QDoubleSpinBox *		widthBox;
	QSpinBox *				stepsBox;
	QDoubleSpinBox *		angleBox;

private:
	QLabel *				help;

	void					SaveSettings();
};

/*
===============================================================================

	The material for faces, and how it lies on those that are selected.

===============================================================================
*/

class idTexturePanel : public QWidget {
public:
							idTexturePanel( idLevelEditor &levelEditor, idAssetPicker *picker );

							// shows the values of the first selected face
	void					Update();
	QString					Material() const;
	void					SetMaterial( const QString &material );

	// for the self test
	idValueEdit *			materialEdit;
	QPushButton *			applyButton;
	QPushButton *			takeButton;			// the material of the selected face
	QDoubleSpinBox *		valueBoxes[NUM_TEXTUREVALUES];
	QPushButton *			toolButtons[NUM_TEXTURETOOLS];

private:
	idLevelEditor &			editor;
};

/*
===============================================================================

	The properties of what is selected.

===============================================================================
*/

class idLevelProperties : public QWidget {
public:
							idLevelProperties( idLevelEditor &levelEditor, idAssetPicker *picker );

							// Shows what is selected now. That's also done if its text is the same, if what its fields depend on
							// has changed
	void					Update( bool always = false );

	// for the self test
	idLevelForm *			form;				// NULL if nothing has one
	QLineEdit *				nameEdit;
	idEntityDefBox *		classBox;
	idValueEdit *			collisionEdit;
	QComboBox *				switchBox;
	QPushButton *			rebuildButton;
	QPushButton *			enterButton;
	QPushButton *			resetButton;		// for what one copy of a prefab changes
	QLabel *				message;

private:
	idLevelEditor &			editor;
	idAssetPicker *			picker;
	QFormLayout *			rows;
	idDeclDocument			mesh;				// the whole block of a mesh
	QLabel *				title;
	QString					formType;
	QByteArray				formText;
	QString					formWords;

	void					SetForm( const QString &type );
	void					BlockEdited( const QByteArray &text, const QString &action );
	void					ShapeEdited( const QByteArray &text );
	void					SetSwitchable( int choice );
	void					Rename();
};

#endif /* !__LEVELPANEL_H__ */
