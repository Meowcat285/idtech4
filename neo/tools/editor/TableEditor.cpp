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

#include <QtCore/QRegularExpression>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>

#include "tools/editor/TableEditor.h"
#include "tools/style/EditorStyle.h"

static const char *	POINT_KEY			= "point";
static const int	MAX_POINT_FIELDS	= 50;
static const int	NAME_INDENT			= 30;		// the same as in the form

/*
================
idTableEditor::idTableEditor
================
*/
idTableEditor::idTableEditor( const asset_t &asset, idAssetPicker *picker ) : idDocumentEditor( asset ), unfolded( true ) {
	view = new idCurveView;
	view->onAdd = [this]( const QPointF &position ) { AddPoint( position ); };
	view->onMove = [this]( const QList<curvePoint_t> &moved ) { MovePoints( moved ); };
	view->onRemove = [this]( const QList<int> &ids ) { RemovePoints( ids ); };
	view->onSelect = [this]() { UpdateSelection(); };

	QWidget *side = new QWidget;
	QVBoxLayout *sideLayout = new QVBoxLayout( side );
	// tables have nothing that belongs above the form
	QFormLayout *header = new QFormLayout;
	form = new idDeclForm( document, picker, header );
	form->hiddenKeys.append( POINT_KEY );
	form->showGroups = false;
	form->SetFooter( CreateSelection() );
	sideLayout->setContentsMargins( 4, 0, 0, 0 );
	sideLayout->addLayout( header );
	sideLayout->addWidget( form, 1 );

	QSplitter *splitter = new QSplitter;
	splitter->addWidget( side );
	splitter->addWidget( view );
	splitter->setStretchFactor( 0, 0 );
	splitter->setStretchFactor( 1, 1 );
	splitter->setSizes( { 260, 700 } );
	splitter->setChildrenCollapsible( false );

	status = new QLabel;
	status->setTextFormat( Qt::PlainText );
	status->setContentsMargins( 4, 2, 4, 2 );
	// a long name shouldn't make the window wider
	status->setSizePolicy( QSizePolicy::Ignored, QSizePolicy::Fixed );

	QVBoxLayout *layout = new QVBoxLayout( this );
	layout->setContentsMargins( 0, 0, 0, 0 );
	layout->setSpacing( 0 );
	layout->addWidget( CreateToolBar() );
	layout->addWidget( splitter, 1 );
	layout->addWidget( status );
	setFocusProxy( view );

	const auto changed = [this]() {
		UpdateButtons();
		if ( onChanged ) {
			onChanged();
		}
	};
	connect( &document.undo, &QUndoStack::indexChanged, this, changed );
	connect( &document.undo, &QUndoStack::cleanChanged, this, changed );
	document.onChanged = [this]() { Changed(); };
}

/*
================
idTableEditor::~idTableEditor
================
*/
idTableEditor::~idTableEditor() {
	// clearing the steps would still report changes
	onChanged = NULL;
	document.onChanged = NULL;
}

/*
================
idTableEditor::CreateToolBar
================
*/
QWidget *idTableEditor::CreateToolBar() {
	QWidget *bar = new QWidget;
	QHBoxLayout *layout = new QHBoxLayout( bar );
	layout->setContentsMargins( 4, 4, 4, 4 );
	layout->setSpacing( 3 );

	const auto button = [this, layout]( editorIcon_t icon, const QString &tip, const std::function<void()> &action ) {
		QToolButton *b = new QToolButton;
		b->setIcon( idEditorStyle::Icon( icon ) );
		b->setToolTip( tip );
		b->setAccessibleName( tip );
		b->setFocusPolicy( Qt::NoFocus );
		connect( b, &QToolButton::clicked, this, action );
		layout->addWidget( b );
		return b;
	};
	QToolButton *openButton = button( ICON_OPEN, "Open a table", std::function<void()>( []() {} ) );
	connect( openButton, &QToolButton::clicked, this, [this, openButton]() {
		if ( onOpen ) {
			onOpen( openButton );
		}
	} );
	saveButton = button( ICON_SAVE, "Save", [this]() {
		if ( onSave ) {
			onSave();
		}
	} );
	layout->addSpacing( 8 );
	undoButton = button( ICON_UNDO, "Undo", [this]() { document.undo.undo(); } );
	redoButton = button( ICON_REDO, "Redo", [this]() { document.undo.redo(); } );
	layout->addStretch( 1 );
	return bar;
}

/*
================
idTableEditor::CreateSelection
================
*/
QWidget *idTableEditor::CreateSelection() {
	selectionPanel = new QWidget;
	QVBoxLayout *layout = new QVBoxLayout( selectionPanel );
	layout->setContentsMargins( 0, 0, 0, 0 );
	layout->setSpacing( 3 );

	const auto toggle = [this]() {
		unfolded = !unfolded;
		selectionLabel->SetArrow( true, unfolded );
		selectionList->setVisible( unfolded );
	};
	selectionCount = new QToolButton;
	selectionCount->setFocusPolicy( Qt::NoFocus );
	selectionCount->setMinimumWidth( 40 );
	selectionCount->setToolTip( "Shows or hides the selected points" );
	selectionCount->setAccessibleName( "Number of selected points" );
	connect( selectionCount, &QToolButton::clicked, this, toggle );
	QHBoxLayout *line = new QHBoxLayout;
	line->addWidget( selectionCount );
	line->addStretch( 1 );
	idPropertyForm *head = new idPropertyForm;
	head->setFieldGrowthPolicy( QFormLayout::AllNonFixedFieldsGrow );
	selectionLabel = head->AddProperty( "Selection", line );
	selectionLabel->SetIndent( NAME_INDENT );
	selectionLabel->SetArrow( true, unfolded );
	selectionLabel->setToolTip( "The points that are selected in the graph" );
	selectionLabel->onClick = toggle;
	layout->addLayout( head );

	selectionList = new QWidget;
	layout->addWidget( selectionList );
	return selectionPanel;
}

/*
================
idTableEditor::Load
================
*/
bool idTableEditor::Load() {
	return document.Load();
}

/*
================
idTableEditor::Refresh
================
*/
void idTableEditor::Refresh( const asset_t *asset ) {
	document.CheckFile( asset );
	Changed();
}

/*
================
idTableEditor::Title
================
*/
QString idTableEditor::Title() const {
	const QString &name = document.Asset().name;
	return "Table Editor: " + ( name.contains( '/' ) ? "/.../" + name.section( '/', -1 ) : name );
}

/*
================
idTableEditor::PointText
================
*/
QString idTableEditor::PointText( double x, double y ) {
	return idCurveView::FormatNumber( x ) + ' ' + idCurveView::FormatNumber( y );
}

/*
================
idTableEditor::Changed
================
*/
void idTableEditor::Changed() {
	static const QRegularExpression	separator( "[\\s,]+" );
	const docBlock_t &				root = document.Root();
	curveData_t						curve = curveData_t();
	int								invalid = 0;

	const auto value = [&root]( const char *key ) {
		const int index = root.Find( key );
		return index >= 0 ? root.values[ index ].value : QString();
	};
	curve.type = value( "type" );
	curve.xMin = value( "xMin" ).toDouble();
	curve.xMax = value( "xMax" ).toDouble();
	curve.yMin = value( "yMin" ).toDouble();
	curve.yMax = value( "yMax" ).toDouble();
	// a key without a value is true
	curve.clamp = root.Find( "clamp" ) >= 0 && ( value( "clamp" ).isEmpty() || value( "clamp" ).toInt() != 0 );
	for ( int i = root.Find( POINT_KEY ); i >= 0; i = root.Find( POINT_KEY, i ) ) {
		const QStringList	numbers = root.values[ i ].value.split( separator, Qt::SkipEmptyParts );
		bool				validX = false;
		bool				validY = false;
		const double		x = numbers.value( 0 ).toDouble( &validX );
		const double		y = numbers.value( 1 ).toDouble( &validY );
		if ( validX && validY && numbers.size() == 2 ) {
			curve.points.append( { i, x, y } );
		} else {
			invalid++;
		}
	}
	std::stable_sort( curve.points.begin(), curve.points.end(), []( const curvePoint_t &a, const curvePoint_t &b ) { return a.x < b.x; } );
	view->SetCurve( curve );
	if ( document.Error().isEmpty() ) {
		form->Update();
	}
	view->setEnabled( document.Error().isEmpty() );
	form->setEnabled( document.Error().isEmpty() );
	UpdateSelection();
	UpdateButtons();

	QString text = "Table: " + document.Asset().name;
	if ( !document.Error().isEmpty() ) {
		text = document.Error().section( '\n', 0, 0 );
	} else if ( invalid ) {
		text += QString( " (%1 of its points can't be read, because they aren't two numbers)" ).arg( invalid );
	} else if ( document.Asset().root == ROOT_ENGINE ) {
		text += " (comes with the engine, saving puts a copy into the project)";
	}
	status->setText( text );
	status->setToolTip( text );
	if ( onChanged ) {
		onChanged();
	}
}

/*
================
idTableEditor::UpdateButtons
================
*/
void idTableEditor::UpdateButtons() {
	saveButton->setEnabled( document.IsModified() );
	undoButton->setEnabled( document.undo.canUndo() );
	redoButton->setEnabled( document.undo.canRedo() );
}

/*
================
idTableEditor::UpdateSelection

Fields for the x and y of each selected point. They stay the same while the same points are selected
================
*/
void idTableEditor::UpdateSelection() {
	QList<curvePoint_t>	points;
	QList<int>			ids;

	for ( const curvePoint_t &point : view->Curve().points ) {
		if ( view->Selection().contains( point.id ) ) {
			points.append( point );
		}
	}
	selectionCount->setText( QString::number( points.size() ) );
	const int hidden = qMax( 0, (int)points.size() - MAX_POINT_FIELDS );
	points = points.mid( 0, MAX_POINT_FIELDS );
	for ( const curvePoint_t &point : points ) {
		ids.append( point.id );
	}

	if ( ids != selectionIds ) {
		selectionIds = ids;
		pointFields.clear();
		// one of the old fields can be what called this
		QLayout *panel = selectionPanel->layout();
		panel->removeWidget( selectionList );
		selectionList->hide();
		selectionList->deleteLater();
		selectionList = new QWidget;
		QVBoxLayout *layout = new QVBoxLayout( selectionList );
		layout->setContentsMargins( NAME_INDENT + 14, 0, 0, 0 );
		layout->setSpacing( 3 );
		for ( int i = 0; i < ids.size(); i++ ) {
			QHBoxLayout *line = new QHBoxLayout;
			line->setSpacing( 4 );
			line->addWidget( new QLabel( QString( "%1." ).arg( i ) ) );
			for ( const char *axis : { "X", "Y" } ) {
				const int	index = pointFields.size();
				QLineEdit *	field = new QLineEdit;
				field->setMinimumWidth( 40 );
				field->setAccessibleName( QString( "%1 of point %2" ).arg( axis ).arg( i ) );
				connect( field, &QLineEdit::editingFinished, this, [this, index]() { FieldEdited( index ); } );
				pointFields.append( field );
				line->addWidget( new QLabel( axis ) );
				line->addWidget( field, 1 );
			}
			layout->addLayout( line );
		}
		if ( hidden ) {
			layout->addWidget( new QLabel( QString( "and %1 more" ).arg( hidden ) ) );
		}
		panel->addWidget( selectionList );
		selectionList->setVisible( unfolded );
	}
	for ( int i = 0; i < points.size(); i++ ) {
		const double values[2] = { points[ i ].x, points[ i ].y };
		for ( int j = 0; j < 2; j++ ) {
			QLineEdit *		field = pointFields[ i * 2 + j ];
			const QString	text = idCurveView::FormatNumber( values[ j ] );
			if ( field->text() != text ) {
				field->setText( text );
				field->setCursorPosition( 0 );
			}
		}
	}
}

/*
================
idTableEditor::FieldEdited
================
*/
void idTableEditor::FieldEdited( int index ) {
	if ( index >= pointFields.size() || !pointFields[ index ]->isModified() ) {
		return;
	}
	bool valid = false;
	const double value = pointFields[ index ]->text().trimmed().replace( ',', '.' ).toDouble( &valid );
	pointFields[ index ]->setModified( false );
	for ( curvePoint_t point : view->Curve().points ) {
		if ( valid && qIsFinite( value ) && point.id == selectionIds[ index / 2 ] ) {
			( index % 2 ? point.y : point.x ) = value;
			MovePoints( { point } );
			break;
		}
	}
	// shows the old value again if it wasn't a number
	UpdateSelection();
}

/*
================
idTableEditor::AddPoint

It gets a place in the text between the ones beside it
================
*/
void idTableEditor::AddPoint( const QPointF &position ) {
	const docBlock_t &	root = document.Root();
	QList<int>			places;
	QList<int>			order;
	int					previous = -1;

	for ( const curvePoint_t &point : view->Curve().points ) {
		if ( point.x <= position.x() ) {
			previous = point.id;
		}
	}
	document.undo.beginMacro( "Add point" );
	if ( root.Find( POINT_KEY ) < 0 ) {
		// a new table. Without a range, this one point would be all of it
		for ( const char *axis : { "x", "y" } ) {
			const QString min = QString( axis ) + "Min";
			const QString max = QString( axis ) + "Max";
			if ( root.Find( min ) < 0 && root.Find( max ) < 0 ) {
				document.AddValue( blockPath_t(), max, "1" );
			}
		}
	}
	document.AddValue( blockPath_t(), POINT_KEY, PointText( position.x(), position.y() ) );
	for ( int i = root.Find( POINT_KEY ); i >= 0; i = root.Find( POINT_KEY, i ) ) {
		places.append( i );
	}
	const int place = places.indexOf( previous ) + 1;
	for ( int i = 0; i < places.size() - 1; i++ ) {
		order.append( i );
	}
	order.insert( place, places.size() - 1 );
	if ( place < places.size() - 1 ) {
		document.ReorderValues( blockPath_t(), places, order );
	}
	document.undo.endMacro();
	view->Select( { places[ place ] } );
}

/*
================
idTableEditor::MovePoints
================
*/
void idTableEditor::MovePoints( const QList<curvePoint_t> &moved ) {
	const QSet<int> selected = view->Selection();

	document.undo.beginMacro( moved.size() > 1 ? "Move points" : "Move point" );
	for ( const curvePoint_t &point : moved ) {
		document.SetValue( blockPath_t(), point.id, PointText( point.x, point.y ) );
	}
	document.undo.endMacro();
	view->Select( selected );
}

/*
================
idTableEditor::RemovePoints
================
*/
void idTableEditor::RemovePoints( QList<int> ids ) {
	// from the end, so that the places of the others stay the same
	std::sort( ids.begin(), ids.end(), std::greater<int>() );
	document.undo.beginMacro( ids.size() > 1 ? "Remove points" : "Remove point" );
	for ( const int id : ids ) {
		document.RemoveValue( blockPath_t(), id );
	}
	document.undo.endMacro();
	view->Select( {} );
}
