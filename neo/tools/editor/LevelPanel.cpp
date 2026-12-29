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

#include <algorithm>
#include <cstring>

#include <QtCore/QSettings>
#include <QtGui/QKeySequence>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QVBoxLayout>

#include "tools/editor/LevelEditor.h"
#include "tools/editor/LevelPanel.h"
#include "tools/style/EditorStyle.h"

static const char *	DEFAULT_SHAPE		= "BoxShape";
static const char *	SHAPE_SUFFIX		= "Shape";
static const char *	PREFAB_EXTENSION	= ".prefab";

/*
===============================================================================

	idLevelPicker

===============================================================================
*/

/*
================
idLevelPicker::FromFile
================
*/
QString idLevelPicker::FromFile( const fieldInfo_t &field, const QString &value ) {
	return field.name == "source" && value.endsWith( PREFAB_EXTENSION, Qt::CaseInsensitive ) ? value.chopped( (int)strlen( PREFAB_EXTENSION ) ) : value;
}

/*
================
idLevelPicker::ToFile
================
*/
QString idLevelPicker::ToFile( const fieldInfo_t &field, const QString &value ) {
	return field.name == "source" && !value.isEmpty() && !value.section( '/', -1 ).contains( '.' ) ? value + PREFAB_EXTENSION : value;
}

/*
================
idLevelPicker::PickEntity
================
*/
void idLevelPicker::PickEntity( const std::function<void( const QString &name )> &picked ) {
	editor.PickEntity( picked );
}

/*
===============================================================================

	Lists

===============================================================================
*/

/*
================
idShapeBox::DisplayName

SpiralStairsShape is Spiral Stairs
================
*/
QString idShapeBox::DisplayName( const QString &className ) {
	QString name = className;

	if ( name.endsWith( SHAPE_SUFFIX ) && name.size() > (int)strlen( SHAPE_SUFFIX ) ) {
		name.chop( (int)strlen( SHAPE_SUFFIX ) );
	}
	return idDeclForm::DisplayName( name );
}

/*
================
idShapeBox::IsKnown
================
*/
bool idShapeBox::IsKnown( const QString &className ) {
	levelShape_t shape;

	for ( int i = 0; levelEngine->GetShape( i, shape ); i++ ) {
		if ( className == QString::fromUtf8( shape.name ) ) {
			return true;
		}
	}
	return false;
}

/*
================
idShapeBox::FindClass
================
*/
QString idShapeBox::FindClass( const QString &displayName ) {
	levelShape_t shape;

	for ( int i = 0; levelEngine->GetShape( i, shape ); i++ ) {
		const QString name = QString::fromUtf8( shape.name );
		if ( DisplayName( name ) == displayName ) {
			return name;
		}
	}
	return QString();
}

/*
================
idShapeBox::CreateList
================
*/
idListPopup *idShapeBox::CreateList() {
	levelShape_t		shape;
	QList<QStringList>	list;

	for ( int i = 0; levelEngine->GetShape( i, shape ); i++ ) {
		list.append( { DisplayName( QString::fromUtf8( shape.name ) ), QString::fromUtf8( shape.description ) } );
	}
	return new idListPopup( "Search shapes", { "Shape", "Description" }, { 130, 300 }, list, this );
}

/*
================
idEntityDefBox::CreateList
================
*/
idListPopup *idEntityDefBox::CreateList() {
	static const char *	kinds[] = { "Point", "Mesh", "Volume" };
	levelEntityDef_t	def;
	QList<QStringList>	list;

	for ( int i = levelEngine->NextEntityDef( 0, def ); i != -1; i = levelEngine->NextEntityDef( i, def ) ) {
		list.append( { QString::fromUtf8( def.name ), kinds[ def.kind ], QString::fromUtf8( def.description ).simplified() } );
	}
	std::sort( list.begin(), list.end(), []( const QStringList &a, const QStringList &b ) { return a[0].compare( b[0], Qt::CaseInsensitive ) < 0; } );
	return new idListPopup( "Search entities", { "Entity", "Shape", "Description" }, { 170, 60, 360 }, list, this );
}

/*
===============================================================================

	idLevelForm

===============================================================================
*/

/*
================
LevelAsset

Only the type matters, because the text isn't from a decl
================
*/
static asset_t LevelAsset( const QString &type ) {
	asset_t asset = asset_t();

	asset.kind = ASSET_DECL;
	asset.type = type;
	return asset;
}

/*
================
idLevelForm::idLevelForm
================
*/
idLevelForm::idLevelForm( const QString &type, idAssetPicker *picker, QUndoStack &steps ) : document( LevelAsset( type ) ) {
	document.steps = &steps;
	QVBoxLayout *layout = new QVBoxLayout( this );
	layout->setContentsMargins( 0, 0, 0, 0 );
	header = new QFormLayout;
	layout->addLayout( header );
	form = new idDeclForm( document, picker, header );
	form->SetSearchHint( type == "levelShape" ? "Shape Settings" : "Properties" );
	form->showGroups = ( type == "levelEntity" || type == "levelInside" );
	form->hiddenKeys = QStringList( { "id", "classname", "name", "enabled" } );
	layout->addWidget( form, 1 );
}

/*
================
idLevelForm::SetText
================
*/
void idLevelForm::SetText( const QByteArray &text ) {
	document.LoadText( text );
	form->Update();
}

/*
===============================================================================

	idCreatePanel

===============================================================================
*/

/*
================
idCreatePanel::idCreatePanel
================
*/
idCreatePanel::idCreatePanel( idLevelEditor &levelEditor, idAssetPicker *picker ) : editor( levelEditor ), materials{ "textures/dev/gray", "textures/common/clip" }, takingSize( false ) {
	kindBox = new QComboBox;
	kindBox->addItems( { "Mesh", "Volume", "Entity" } );
	kindBox->setAccessibleName( "Kind" );
	kindBox->setToolTip( "Meshes can be seen. Volumes are invisible, and their material decides what they do" );
	connect( kindBox, &QComboBox::activated, this, [this]() { Apply(); } );

	entityBox = new idEntityDefBox;
	entityBox->setAccessibleName( "Entity" );
	entityBox->setPlaceholderText( "Choose an entity" );
	entityBox->onPick = [this]( const QString &name ) { SetEntity( name ); };
	shapeBox = new idShapeBox;
	shapeBox->setAccessibleName( "Shape" );
	shapeBox->onPick = [this]( const QString &name ) { SetShape( idShapeBox::FindClass( name ) ); };
	shapeBox->SetShape( DEFAULT_SHAPE );

	fieldInfo_t material = fieldInfo_t();
	material.name = "material";
	material.type = EDITFIELD_DECL;
	material.options.append( "material" );
	materialEdit = new idValueEdit( material, picker );
	materialEdit->onEdited = [this]( const QString &name ) { SetMaterial( name ); };

	shapeForm = new idLevelForm( "levelShape", picker, editor.Undo() );
	shapeForm->document.onEdit = [this]( const QByteArray &text, const QString & ) { ShapeEdited( text ); };

	help = new QLabel;
	help->setWordWrap( true );
	help->setTextFormat( Qt::PlainText );
	createButton = new QPushButton( "Create" );
	createButton->setToolTip( "Adds what is in the box to the level (Enter)" );
	connect( createButton, &QPushButton::clicked, this, [this]() { editor.FinishCreate(); } );
	QPushButton *cancelButton = new QPushButton( "Cancel" );
	cancelButton->setToolTip( "Ends the create tool (Escape)" );
	connect( cancelButton, &QPushButton::clicked, this, [this]() { editor.SetCreating( false ); } );
	QHBoxLayout *buttons = new QHBoxLayout;
	buttons->addStretch( 1 );
	buttons->addWidget( createButton );
	buttons->addWidget( cancelButton );

	rows = new QFormLayout;
	rows->addRow( "Create", kindBox );
	rows->addRow( "Entity", entityBox );
	rows->addRow( "Shape", shapeBox );
	rows->addRow( "Material", materialEdit );
	QVBoxLayout *layout = new QVBoxLayout( this );
	layout->setContentsMargins( 6, 6, 6, 6 );
	layout->addLayout( rows );
	layout->addWidget( shapeForm, 1 );
	layout->addWidget( help );
	layout->addLayout( buttons );
}

/*
================
idCreatePanel::Kind
================
*/
levelCreateKind_t idCreatePanel::Kind() const {
	return (levelCreateKind_t)kindBox->currentIndex();
}

/*
================
idCreatePanel::Apply
================
*/
void idCreatePanel::Apply() {
	const QString shape = shapeBox->Shape();

	// it can be gone after a script was changed
	if ( !idShapeBox::IsKnown( shape ) ) {
		shapeBox->SetShape( DEFAULT_SHAPE );
	}
	QByteArray &text = shapeTexts[ shapeBox->Shape() ];
	if ( text.isEmpty() ) {
		text = "shape " + shapeBox->Shape().toUtf8() + " {\n}";
	}
	shapeForm->SetText( text );

	const levelCreateKind_t	kind = Kind();
	const QByteArray		name = entityDef.toUtf8();
	const QByteArray		material = materials[ kind == CREATE_VOLUME ].toUtf8();
	const levelCreate_t		create = { kind, name, text, material };
	if ( kind == CREATE_ENTITY && entityDef.isEmpty() ) {
		editor.level->SetCreate( NULL );
	} else if ( !editor.level->SetCreate( &create ) ) {
		editor.ShowHint( QString::fromUtf8( editor.level->GetError() ) );
	} else {
		editor.ShowHint( QString() );
	}
	UpdateRows();
	BoxChanged();
	editor.SelectionChanged();
}

/*
================
idCreatePanel::UpdateRows
================
*/
void idCreatePanel::UpdateRows() {
	const levelCreateKind_t	kind = Kind();
	const bool				needsBox = editor.level->NeedsBox();
	levelEntityKind_t		entityKind = ENTITY_POINT;

	if ( kind == CREATE_ENTITY && !entityDef.isEmpty() ) {
		levelEngine->GetEntityKind( entityDef.toUtf8(), entityKind );
	}
	entityBox->SetName( entityDef );
	materialEdit->SetValue( materials[ kind == CREATE_VOLUME ] );
	rows->setRowVisible( entityBox, kind == CREATE_ENTITY );
	rows->setRowVisible( shapeBox, needsBox );
	rows->setRowVisible( materialEdit, needsBox && ( kind != CREATE_ENTITY || entityKind == ENTITY_MESH ) );
	shapeForm->setVisible( needsBox );
	createButton->setVisible( needsBox );
}

/*
================
idCreatePanel::BoxChanged
================
*/
void idCreatePanel::BoxChanged() {
	float		mins[3], maxs[3];
	const bool	hasBox = editor.level->GetCreateBox( mins, maxs );

	createButton->setEnabled( hasBox );
	if ( editor.level->NeedsBox() ) {
		help->setText( hasBox ? "Drag the handles to change the size, and press Enter to create it." : "Drag a box in a view." );
	} else if ( editor.level->IsCreating() ) {
		help->setText( "Click where it should be." );
	} else {
		help->setText( QString() );
	}
	if ( !hasBox ) {
		return;
	}
	QStringList size;
	for ( int i = 0; i < 3; i++ ) {
		size.append( QString::number( qRound64( ( maxs[i] - mins[i] ) * 1000.0 ) / 1000.0 ) );
	}
	// the box has this size already
	const int index = shapeForm->document.Root().Find( "size" );
	takingSize = true;
	if ( index >= 0 ) {
		shapeForm->document.SetValue( blockPath_t(), index, size.join( ' ' ) );
	} else {
		shapeForm->document.AddValue( blockPath_t(), "size", size.join( ' ' ) );
	}
	takingSize = false;
}

/*
================
idCreatePanel::ShapeEdited
================
*/
void idCreatePanel::ShapeEdited( const QByteArray &text ) {
	float mins[3], maxs[3];

	shapeForm->SetText( text );
	if ( takingSize ) {
		shapeTexts[ shapeBox->Shape() ] = text;
		return;
	}
	const docBlock_t &	root = shapeForm->document.Root();
	const int			index = root.Find( "size" );
	const QStringList	size = index >= 0 ? root.values[ index ].value.split( ' ', Qt::SkipEmptyParts ) : QStringList();

	shapeTexts[ shapeBox->Shape() ] = text;
	if ( editor.level->GetCreateBox( mins, maxs ) ) {
		for ( int i = 0; i < 3; i++ ) {
			const float value = size.size() == 3 ? size[i].toFloat() : 0.0f;
			maxs[i] = value > 0.0f ? mins[i] + value : maxs[i];
		}
		editor.level->SetCreateBox( mins, maxs );
	}
	Apply();
}

/*
================
idCreatePanel::SetKind
================
*/
void idCreatePanel::SetKind( levelCreateKind_t kind ) {
	kindBox->setCurrentIndex( kind );
	Apply();
}

/*
================
idCreatePanel::SetShape
================
*/
void idCreatePanel::SetShape( const QString &className ) {
	if ( !className.isEmpty() ) {
		shapeBox->SetShape( className );
		Apply();
	}
}

/*
================
idCreatePanel::SetEntity
================
*/
void idCreatePanel::SetEntity( const QString &name ) {
	entityDef = name;
	Apply();
}

/*
================
idCreatePanel::SetMaterial
================
*/
void idCreatePanel::SetMaterial( const QString &material ) {
	materials[ Kind() == CREATE_VOLUME ] = material;
	Apply();
}

/*
================
idCreatePanel::ToggleInside
================
*/
bool idCreatePanel::ToggleInside() {
	idValueEdit *edit = editor.level->NeedsBox() ? shapeForm->form->FindEdit( "inside" ) : NULL;

	if ( !edit ) {
		return false;
	}
	edit->Toggle();
	return true;
}

/*
===============================================================================

	idMeshPanel

===============================================================================
*/

typedef struct meshTool_s {
	const char *			name;
	const char *			key;
	int						modes;			// bits for corners, edges and faces
	const char *			tip;
} meshTool_t;

static const int MESHMODE_CORNERS	= 1 << SELECT_CORNERS;
static const int MESHMODE_EDGES		= 1 << SELECT_EDGES;
static const int MESHMODE_FACES		= 1 << SELECT_FACES;

static const meshTool_t meshTools[NUM_MESHTOOLS] = {
	{ "Bevel",		"L",				MESHMODE_EDGES,						"Cuts off the selected edges, or makes them round with more than one step" },
	{ "Bridge",		"J",				MESHMODE_EDGES | MESHMODE_FACES,	"Connects two faces with a tunnel, or two rows of edges at openings with new faces" },
	{ "Fill",		"P",				MESHMODE_EDGES,						"Closes the opening that the selected edge is at" },
	{ "Connect",	"V",				MESHMODE_CORNERS | MESHMODE_EDGES,	"Cuts faces between two of their corners, or between the middles of the selected edges" },
	{ "Merge",		"M",				MESHMODE_CORNERS | MESHMODE_EDGES,	"Makes one corner of the selected ones, in the middle between them. Each edge becomes a corner" },
	{ "Dissolve",	"Shift+Delete",		MESHMODE_CORNERS | MESHMODE_EDGES | MESHMODE_FACES,	"Removes corners or edges, and makes one face of those around them. Faces beside each other become one" },
	{ "Smooth",		"S",				MESHMODE_EDGES | MESHMODE_FACES,	"Makes the light on edges soft, or hard again. With faces, the angle decides which of the edges between them are soft" }
};

/*
================
idMeshPanel::idMeshPanel
================
*/
idMeshPanel::idMeshPanel( idLevelEditor &editor ) {
	const QSettings	settings;
	QGridLayout *	grid = new QGridLayout;

	QLabel *title = new QLabel( "Mesh Tools" );
	QFont bold = title->font();
	bold.setBold( true );
	title->setFont( bold );

	for ( int i = 0; i < NUM_MESHTOOLS; i++ ) {
		buttons[i] = new QPushButton( meshTools[i].name );
		buttons[i]->setToolTip( QString( "%1 (%2)" ).arg( meshTools[i].tip, QKeySequence( meshTools[i].key ).toString( QKeySequence::NativeText ) ) );
		buttons[i]->setFocusPolicy( Qt::NoFocus );
		connect( buttons[i], &QPushButton::clicked, this, [&editor, i]() { editor.UseMeshTool( (levelMeshTool_t)i ); } );
		grid->addWidget( buttons[i], i / 2, i % 2 );
	}
	deleteButton = new QPushButton( "Delete" );
	deleteButton->setToolTip( "Deletes faces, also those that the selected corners or edges belong to (Delete)" );
	deleteButton->setFocusPolicy( Qt::NoFocus );
	connect( deleteButton, &QPushButton::clicked, this, [&editor]() { editor.Delete(); } );
	grid->addWidget( deleteButton, NUM_MESHTOOLS / 2, NUM_MESHTOOLS % 2 );

	widthBox = new QDoubleSpinBox;
	widthBox->setRange( 0.125, 1024.0 );
	widthBox->setDecimals( 3 );
	widthBox->setValue( settings.value( "levelEditor/bevelWidth", 8.0 ).toDouble() );
	widthBox->setToolTip( "How much of the faces beside an edge a bevel takes" );
	widthBox->setAccessibleName( "Bevel width" );
	stepsBox = new QSpinBox;
	stepsBox->setRange( 1, 32 );
	stepsBox->setValue( settings.value( "levelEditor/bevelSteps", 1 ).toInt() );
	stepsBox->setToolTip( "How many faces a bevel has. With more than one, the edge is round" );
	stepsBox->setAccessibleName( "Bevel steps" );
	angleBox = new QDoubleSpinBox;
	angleBox->setRange( 0.0, 180.0 );
	angleBox->setDecimals( 1 );
	angleBox->setValue( settings.value( "levelEditor/smoothAngle", 40.0 ).toDouble() );
	angleBox->setToolTip( "In degrees. Smooth makes the edges between faces with a larger angle hard" );
	angleBox->setAccessibleName( "Smooth angle" );
	connect( widthBox, &QDoubleSpinBox::valueChanged, this, [this]() { SaveSettings(); } );
	connect( stepsBox, &QSpinBox::valueChanged, this, [this]() { SaveSettings(); } );
	connect( angleBox, &QDoubleSpinBox::valueChanged, this, [this]() { SaveSettings(); } );
	QFormLayout *rows = new QFormLayout;
	rows->addRow( "Bevel Width", widthBox );
	rows->addRow( "Bevel Steps", stepsBox );
	rows->addRow( "Smooth Angle", angleBox );

	help = new QLabel;
	help->setTextFormat( Qt::PlainText );
	help->setWordWrap( true );

	QVBoxLayout *layout = new QVBoxLayout( this );
	layout->setContentsMargins( 6, 6, 6, 6 );
	layout->addWidget( title );
	layout->addLayout( grid );
	layout->addLayout( rows );
	layout->addWidget( help );
	layout->addStretch( 1 );
}

/*
================
idMeshPanel::SetMode
================
*/
void idMeshPanel::SetMode( selectMode_t mode ) {
	for ( int i = 0; i < NUM_MESHTOOLS; i++ ) {
		buttons[i]->setEnabled( ( meshTools[i].modes & ( 1 << mode ) ) != 0 );
	}
	help->setText( mode == SELECT_FACES ? "Hold Shift and drag selected faces, or their arrows, to extrude them."
					: mode == SELECT_EDGES ? "Hold Shift and drag the arrows of edges at an opening to extrude them." : "" );
}

/*
================
idMeshPanel::Settings
================
*/
levelMeshToolSettings_t idMeshPanel::Settings() const {
	levelMeshToolSettings_t settings;

	settings.bevelWidth = widthBox->value();
	settings.bevelSteps = stepsBox->value();
	settings.smoothAngle = angleBox->value();
	return settings;
}

/*
================
idMeshPanel::SaveSettings
================
*/
void idMeshPanel::SaveSettings() {
	QSettings settings;

	settings.setValue( "levelEditor/bevelWidth", widthBox->value() );
	settings.setValue( "levelEditor/bevelSteps", stepsBox->value() );
	settings.setValue( "levelEditor/smoothAngle", angleBox->value() );
}

/*
===============================================================================

	idTexturePanel

===============================================================================
*/

/*
================
idTexturePanel::idTexturePanel
================
*/
idTexturePanel::idTexturePanel( idLevelEditor &levelEditor, idAssetPicker *picker ) : editor( levelEditor ) {
	static const char *valueNames[NUM_TEXTUREVALUES][2] = {
		{ "Width",		"How many units the texture covers before it repeats" },
		{ "Height",		"How many units the texture covers before it repeats" },
		{ "Rotation",	"In degrees, counter-clockwise. Selected faces of a mesh turn around their middle" },
		{ "Offset X",	"How many units the texture is moved to its right" },
		{ "Offset Y",	"How many units the texture is moved to its bottom" }
	};
	static const char *tools[NUM_TEXTURETOOLS][2] = {
		{ "Align to World",	"Puts the texture on like on new faces, so that it goes on in the ones next to them" },
		{ "Align to Face",	"Puts the texture on straight, also if the face is sloped, and starts in its upper left corner" },
		{ "Fit",			"Puts the texture once onto each face" },
		{ "Continue",		"Lets the texture of the face that was selected first go on over the edges to the others" }
	};

	QLabel *title = new QLabel( "Material" );
	QFont bold = title->font();
	bold.setBold( true );
	title->setFont( bold );

	fieldInfo_t material = fieldInfo_t();
	material.name = "material";
	material.type = EDITFIELD_DECL;
	material.options.append( "material" );
	materialEdit = new idValueEdit( material, picker );
	materialEdit->setToolTip( "The material to put on faces" );
	materialEdit->onEdited = [this]( const QString &name ) { SetMaterial( name ); };
	materialEdit->SetValue( QSettings().value( "levelEditor/material", "textures/dev/gray" ).toString() );

	const auto button = []( const char *name, const QString &tip ) {
		QPushButton *b = new QPushButton( name );
		b->setToolTip( tip );
		b->setFocusPolicy( Qt::NoFocus );
		return b;
	};
	applyButton = button( "Apply", QString( "Puts the material on the selected faces (%1)" ).arg( QKeySequence( "Shift+T" ).toString( QKeySequence::NativeText ) ) );
	connect( applyButton, &QPushButton::clicked, this, [this]() { editor.ApplyMaterial(); } );
	takeButton = button( "Take from Face", "Chooses the material of the selected face" );
	connect( takeButton, &QPushButton::clicked, this, [this]() {
		levelTexture_t texture;
		if ( editor.level->GetTexture( texture ) ) {
			SetMaterial( QString::fromUtf8( texture.material ) );
		}
	} );
	QHBoxLayout *materialButtons = new QHBoxLayout;
	materialButtons->addWidget( applyButton );
	materialButtons->addWidget( takeButton );

	QFormLayout *rows = new QFormLayout;
	for ( int i = 0; i < NUM_TEXTUREVALUES; i++ ) {
		QDoubleSpinBox *box = valueBoxes[i] = new QDoubleSpinBox;
		box->setRange( i <= TEXTURE_HEIGHT ? 0.125 : i == TEXTURE_ROTATION ? -360.0 : -65536.0, i == TEXTURE_ROTATION ? 360.0 : 65536.0 );
		box->setSingleStep( i <= TEXTURE_HEIGHT ? 8.0 : i == TEXTURE_ROTATION ? 15.0 : 1.0 );
		box->setDecimals( 3 );
		// each change is a step for undo
		box->setKeyboardTracking( false );
		box->setToolTip( valueNames[i][1] );
		box->setAccessibleName( valueNames[i][0] );
		connect( box, &QDoubleSpinBox::valueChanged, this, [this, i]( double value ) { editor.SetTextureValue( i, value ); } );
		rows->addRow( valueNames[i][0], box );
	}
	QGridLayout *grid = new QGridLayout;
	for ( int i = 0; i < NUM_TEXTURETOOLS; i++ ) {
		toolButtons[i] = button( tools[i][0], tools[i][1] );
		connect( toolButtons[i], &QPushButton::clicked, this, [this, i]() { editor.UseTextureTool( (levelTextureTool_t)i ); } );
		grid->addWidget( toolButtons[i], i / 2, i % 2 );
	}

	QVBoxLayout *layout = new QVBoxLayout( this );
	layout->setContentsMargins( 6, 6, 6, 6 );
	layout->addWidget( title );
	layout->addWidget( materialEdit );
	layout->addLayout( materialButtons );
	layout->addLayout( rows );
	layout->addLayout( grid );
}

/*
================
idTexturePanel::Material
================
*/
QString idTexturePanel::Material() const {
	return materialEdit->Value();
}

/*
================
idTexturePanel::SetMaterial
================
*/
void idTexturePanel::SetMaterial( const QString &material ) {
	materialEdit->SetValue( material );
	QSettings().setValue( "levelEditor/material", material );
}

/*
================
idTexturePanel::Update
================
*/
void idTexturePanel::Update() {
	levelTexture_t	texture;
	const bool		hasFace = editor.level->GetTexture( texture );

	applyButton->setEnabled( hasFace );
	takeButton->setEnabled( hasFace );
	for ( int i = 0; i < NUM_TEXTUREVALUES; i++ ) {
		const QSignalBlocker blocker( valueBoxes[i] );
		valueBoxes[i]->setEnabled( hasFace );
		if ( hasFace ) {
			valueBoxes[i]->setValue( texture.values[i] );
		}
	}
	for ( QPushButton *button : toolButtons ) {
		button->setEnabled( hasFace );
	}
}

/*
===============================================================================

	idLevelProperties

===============================================================================
*/

/*
================
idLevelProperties::idLevelProperties
================
*/
idLevelProperties::idLevelProperties( idLevelEditor &levelEditor, idAssetPicker *assetPicker ) : form( NULL ), editor( levelEditor ), picker( assetPicker ), mesh( LevelAsset( "levelMesh" ) ) {
	mesh.steps = &editor.Undo();
	mesh.onEdit = [this]( const QByteArray &text, const QString &action ) { BlockEdited( text, action ); };

	title = new QLabel;
	title->setTextFormat( Qt::PlainText );
	QFont bold = title->font();
	bold.setBold( true );
	title->setFont( bold );

	nameEdit = new QLineEdit;
	nameEdit->setAccessibleName( "Name" );
	nameEdit->setToolTip( "Scripts and other entities use this name. Keys in the same file that have it change too" );
	connect( nameEdit, &QLineEdit::editingFinished, this, [this]() { Rename(); } );
	classBox = new idEntityDefBox;
	classBox->setAccessibleName( "Class" );
	classBox->onPick = [this]( const QString &name ) {
		const int index = form ? form->document.Root().Find( "classname" ) : -1;
		if ( index >= 0 ) {
			form->document.SetValue( blockPath_t(), index, name );
		}
	};

	fieldInfo_t collision = fieldInfo_t();
	collision.name = "collision";
	collision.type = EDITFIELD_CHOICE;
	collision.options = QStringList( { "auto", "mesh", "hull", "none" } );
	collisionEdit = new idValueEdit( collision, picker );
	collisionEdit->setToolTip( "auto is solid if the mesh is closed and convex, mesh collides with the faces, and hull is the smallest convex shape around it" );
	collisionEdit->onEdited = [this]( const QString &value ) {
		const int index = mesh.Root().Find( "collision" );
		if ( index < 0 ) {
			mesh.AddValue( blockPath_t(), "collision", value );
		} else if ( value == "auto" ) {
			mesh.RemoveValue( blockPath_t(), index );
		} else {
			mesh.SetValue( blockPath_t(), index, value );
		}
	};

	switchBox = new QComboBox;
	switchBox->addItems( { "No", "Yes, starts enabled", "Yes, starts disabled" } );
	switchBox->setAccessibleName( "Switchable" );
	switchBox->setToolTip( "If scripts can enable and disable it. Otherwise it becomes a part of the level when that is built, which is faster to draw" );
	connect( switchBox, &QComboBox::activated, this, [this]( int index ) { SetSwitchable( index ); } );

	rebuildButton = new QPushButton( "Rebuild All Shapes" );
	rebuildButton->setToolTip( "Makes all meshes in the level again that come from a shape, after its script was changed" );
	connect( rebuildButton, &QPushButton::clicked, this, [this]() { editor.RebuildShapes(); } );
	resetButton = new QPushButton( "Reset All Changes" );
	resetButton->setToolTip( "Makes this copy like the file of the prefab again" );
	connect( resetButton, &QPushButton::clicked, this, [this]() {
		if ( editor.level->IsOverriding() ) {
			editor.ChangeCopy( "override values {\n}" );
		} else {
			editor.ResetOverrides();
		}
	} );
	enterButton = new QPushButton( "Enter Prefab" );
	enterButton->setToolTip( "Opens the prefab, so that what is in it can be changed" );
	connect( enterButton, &QPushButton::clicked, this, [this]() { editor.EnterSelected(); } );
	message = new QLabel;
	message->setWordWrap( true );
	message->setTextFormat( Qt::PlainText );
	message->setAlignment( Qt::AlignTop );

	rows = new QFormLayout;
	rows->addRow( "Name", nameEdit );
	rows->addRow( "Class", classBox );
	rows->addRow( "Collision", collisionEdit );
	rows->addRow( "Switchable", switchBox );
	QVBoxLayout *layout = new QVBoxLayout( this );
	layout->setContentsMargins( 6, 6, 6, 6 );
	layout->addWidget( title );
	layout->addLayout( rows );
	layout->addWidget( message );
	layout->addWidget( enterButton );
	layout->addWidget( resetButton );
	layout->addStretch( 0 );
	layout->addWidget( rebuildButton );
}

/*
================
idLevelProperties::SetForm
================
*/
void idLevelProperties::SetForm( const QString &type ) {
	if ( type == formType ) {
		return;
	}
	if ( form ) {
		// one of its fields can be the one that was changed, and hiding it can still report another change
		idLevelForm *old = form;
		form = NULL;
		old->hide();
		old->deleteLater();
	}
	formType = type;
	formText.clear();
	if ( type.isEmpty() ) {
		return;
	}
	idLevelForm *now = form = new idLevelForm( type, picker, editor.Undo() );
	form->document.onEdit = [this, now]( const QByteArray &text, const QString &action ) {
		if ( now != form ) {
			return;
		}
		if ( formType == "levelShape" ) {
			ShapeEdited( text );
		} else if ( formType == "levelInside" ) {
			if ( !editor.ChangeCopy( text ) ) {
				Update( true );
			}
		} else {
			BlockEdited( text, action );
		}
	};
	QVBoxLayout *box = static_cast<QVBoxLayout *>( layout() );
	box->insertWidget( box->count() - 2, form, 1 );
}

/*
================
idLevelProperties::Update
================
*/
void idLevelProperties::Update( bool always ) {
	levelBlock_t		block;
	levelSelection_t	info;
	levelInside_t		inside, copy;
	levelOverride_t		override;
	const bool			isInside = editor.level->GetInside( inside );
	const bool			hasCopy = !isInside && editor.level->GetCopy( copy );
	const bool			isOverride = hasCopy && editor.level->IsOverriding();
	const bool			found = !isInside && editor.level->GetSelectedBlock( block );
	const QString		type = found ? QString::fromUtf8( block.type ).toLower() : QString();
	QByteArray			text;

	if ( found ) {
		text = editor.Text( block.file ).mid( block.start, block.length );
		text.replace( "\r\n", "\n" );
	}
	const bool isEntity = ( type == "entity" );
	const bool isMesh = ( type == "mesh" );
	const bool isPrefab = ( type == "prefab" );
	QString formFor = isEntity ? "levelEntity" : type == "model" ? "levelModel" : isPrefab ? "levelPrefab" : type == "volume" ? "levelVolume" : QString();
	QString words;

	title->setText( type.isEmpty() ? QString() : type.left( 1 ).toUpper() + type.mid( 1 ) );
	title->setVisible( found || isInside || isOverride );
	rows->setRowVisible( nameEdit, isEntity || isPrefab || type == "model" );
	rows->setRowVisible( classBox, isEntity );
	rows->setRowVisible( collisionEdit, isMesh );
	rows->setRowVisible( switchBox, isPrefab );

	bool hasShape = false;
	if ( isMesh ) {
		mesh.LoadText( text );
		const int index = mesh.Root().Find( "collision" );
		collisionEdit->SetValue( index >= 0 ? mesh.Root().values[ index ].value : QString( "auto" ) );
		collisionEdit->SetModified( index >= 0 );
		for ( int i = 0; i < (int)mesh.Root().blocks.size(); i++ ) {
			const docBlock_t &shape = mesh.Root().blocks[i];
			if ( shape.type.compare( "shape", Qt::CaseInsensitive ) == 0 ) {
				formFor = "levelShape";
				hasShape = idShapeBox::IsKnown( shape.name );
				text = mesh.BlockText( { i } );
				title->setText( "Mesh, " + idShapeBox::DisplayName( shape.name ) );
				if ( !hasShape ) {
					words = QString( "The script with the shape %1 is gone, so its settings can't be changed." ).arg( shape.name );
				}
			}
		}
	} else if ( isInside ) {
		title->setText( QString( "%1 in %2" ).arg( QString::fromUtf8( inside.name ), QString::fromUtf8( inside.prefab ) ) );
		words = "Enter the prefab to change it.";
	} else if ( isOverride ) {
		title->setText( QString( "%1, only in this copy" ).arg( QString::fromUtf8( copy.name ) ) );
		text = copy.text;
		if ( text.isEmpty() ) {
			words = "Only entities and models with a name can be different in one copy of a prefab. Press O to edit all copies.";
		} else {
			formFor = "levelInside";
		}
	} else if ( isPrefab ) {
		QStringList changed, missing;
		for ( int i = 0; editor.level->GetOverride( i, override ); i++ ) {
			( override.missing ? missing : changed ).append( QString::fromUtf8( override.name ) );
		}
		if ( !changed.isEmpty() ) {
			words = QString( "This copy changes %1." ).arg( changed.join( ", " ) );
		}
		if ( !missing.isEmpty() ) {
			words += QString( "%1The prefab has nothing with the name %2, so these changes do nothing." ).arg( words.isEmpty() ? "" : " ", missing.join( ", " ) );
		}
	} else if ( !found ) {
		editor.level->GetSelection( info );
		words = info.num == 0 ? "Select something to see its properties, or press B to create something new."
				: editor.level->GetSelectMode() < SELECT_MESHES ? "Properties are for whole meshes (4) and objects (5)." : "More than one thing is selected.";
	}
	if ( hasCopy && !isOverride && copy.changed ) {
		words += QString( "%1This copy overrides some of these values, so changes to them can only be seen in other copies." ).arg( words.isEmpty() ? "" : " " );
	}
	rebuildButton->setVisible( hasShape );
	enterButton->setVisible( isInside || isPrefab );
	resetButton->setVisible( isOverride ? copy.changed : isPrefab && !words.isEmpty() );
	resetButton->setText( isOverride ? "Reset Changes" : "Reset All Changes" );

	SetForm( formFor );
	if ( form && text == formText && words == formWords && !always ) {
		return;
	}
	formWords = words;
	message->setText( words );
	message->setVisible( !words.isEmpty() );
	if ( !form ) {
		return;
	}
	form->setEnabled( !isMesh || hasShape );
	formText = text;
	form->SetText( text );
	const docBlock_t &root = form->document.Root();
	if ( !nameEdit->hasFocus() || !nameEdit->isModified() ) {
		nameEdit->setText( root.name );
	}
	if ( isEntity ) {
		const int index = root.Find( "classname" );
		const QString className = index >= 0 ? root.values[ index ].value : QString();
		levelEntityKind_t kind;
		classBox->SetName( className );
		if ( !levelEngine->GetEntityKind( className.toUtf8(), kind ) ) {
			message->setText( QString( "The project has no entityDef with the name %1." ).arg( className ) );
			message->show();
		}
	} else if ( isPrefab ) {
		const int index = root.Find( "enabled" );
		switchBox->setCurrentIndex( index < 0 ? 0 : root.values[ index ].value == "0" ? 2 : 1 );
	}
}

/*
================
idLevelProperties::BlockEdited
================
*/
void idLevelProperties::BlockEdited( const QByteArray &text, const QString &action ) {
	if ( !editor.ReplaceBlock( text, action ) ) {
		// the fields show what is in the level again
		Update( true );
	}
}

/*
================
idLevelProperties::ShapeEdited
================
*/
void idLevelProperties::ShapeEdited( const QByteArray &text ) {
	if ( !editor.ChangeShape( text ) ) {
		Update( true );
	}
}

/*
================
idLevelProperties::SetSwitchable
================
*/
void idLevelProperties::SetSwitchable( int choice ) {
	if ( !form ) {
		return;
	}
	const int index = form->document.Root().Find( "enabled" );
	if ( choice == 0 ) {
		form->document.RemoveValue( blockPath_t(), index );
	} else if ( index >= 0 ) {
		form->document.SetValue( blockPath_t(), index, choice == 1 ? "1" : "0" );
	} else {
		form->document.AddValue( blockPath_t(), "enabled", choice == 1 ? "1" : "0" );
	}
}

/*
================
idLevelProperties::Rename
================
*/
void idLevelProperties::Rename() {
	if ( !nameEdit->isModified() ) {
		return;
	}
	nameEdit->setModified( false );
	if ( !editor.Rename( nameEdit->text().trimmed() ) ) {
		Update( true );
	}
}
