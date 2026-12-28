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

#include <QtCore/QPointer>
#include <QtCore/QSignalBlocker>
#include <QtCore/QMimeData>
#include <QtGui/QDropEvent>
#include <QtGui/QContextMenuEvent>
#include <QtGui/QKeyEvent>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QColorDialog>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QCompleter>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMenu>
#include <QtWidgets/QToolButton>

#include "tools/editor/AssetBrowser.h"
#include "tools/editor/FlagsBox.h"
#include "tools/editor/PickBox.h"
#include "tools/editor/ValueEdit.h"
#include "tools/style/EditorStyle.h"

/*
================
idValueEdit::idValueEdit
================
*/
idValueEdit::idValueEdit( const fieldInfo_t &fieldInfo, idAssetPicker *assetPicker ) : field( fieldInfo ), picker( assetPicker ), check( NULL ), combo( NULL ), classBox( NULL ), flagsBox( NULL ),
							text( NULL ), numbers{ NULL, NULL, NULL }, axes{ NULL, NULL, NULL }, modified( false ), dropping( false ), colorButton( NULL ), clearButton( NULL ), showButton( NULL ), editButton( NULL ) {
	QHBoxLayout *layout = new QHBoxLayout( this );
	layout->setContentsMargins( 0, 0, 0, 0 );
	layout->setSpacing( 3 );

	const auto button = [layout]( editorIcon_t icon, const QString &tip ) {
		QToolButton *b = new QToolButton;
		if ( icon != NUM_EDITORICONS ) {
			b->setIcon( idEditorStyle::Icon( icon ) );
		}
		b->setToolTip( tip );
		b->setAccessibleName( tip );
		b->setAutoRaise( true );
		b->setFocusPolicy( Qt::NoFocus );
		layout->addWidget( b );
		return b;
	};

	switch ( field.type ) {
		case EDITFIELD_BOOL:
			check = new QCheckBox;
			check->setAccessibleName( field.name );
			check->installEventFilter( this );
			connect( check, &QCheckBox::clicked, this, [this]( bool checked ) { Edit( checked ? "1" : "0" ); } );
			layout->addWidget( check );
			layout->addStretch( 1 );
			setFocusProxy( check );
			return;
		case EDITFIELD_CHOICE:
			combo = new QComboBox;
			combo->addItems( field.options );
			combo->setAccessibleName( field.name );
			combo->setFocusPolicy( Qt::StrongFocus );
			combo->installEventFilter( this );
			combo->setSizeAdjustPolicy( QComboBox::AdjustToMinimumContentsLengthWithIcon );
			connect( combo, &QComboBox::activated, this, [this]() { Edit( combo->currentText() ); } );
			layout->addWidget( combo, 1 );
			setFocusProxy( combo );
			return;
		case EDITFIELD_FLAGS:
			flagsBox = new idFlagsBox( field.options );
			flagsBox->setAccessibleName( field.name );
			flagsBox->installEventFilter( this );
			flagsBox->onEdited = [this]( const QString &flags ) { Edit( flags ); };
			layout->addWidget( flagsBox, 1 );
			setFocusProxy( flagsBox );
			return;
		case EDITFIELD_CLASS:
			classBox = new idClassBox;
			classBox->setAccessibleName( field.name );
			classBox->onPick = [this]( const QString &name ) { Edit( name ); };
			layout->addWidget( classBox, 1 );
			setFocusProxy( classBox );
			return;
		case EDITFIELD_VECTOR:
		case EDITFIELD_ANGLES:
		case EDITFIELD_COLOR:
			for ( int i = 0; i < 3; i++ ) {
				const char *names = field.type == EDITFIELD_VECTOR ? "XYZ" : field.type == EDITFIELD_ANGLES ? "PYR" : "RGB";
				axes[ i ] = new QLabel( QString( names[ i ] ) );
				layout->addWidget( axes[ i ] );
				numbers[ i ] = CreateLineEdit();
				numbers[ i ]->setAccessibleName( field.name + ' ' + names[ i ] );
				numbers[ i ]->setMinimumWidth( 36 );
				layout->addWidget( numbers[ i ], 1 );
			}
			break;
		default:
			break;
	}
	text = CreateLineEdit();
	layout->addWidget( text, 1 );
	setFocusProxy( text );

	if ( field.type == EDITFIELD_ENTITY && picker && picker->CanPickEntity() ) {
		QToolButton *pick = button( NUM_EDITORICONS, "Click on the entity in a view" );
		pick->setText( "Pick" );
		connect( pick, &QToolButton::clicked, this, [this]() {
			const QPointer<idValueEdit> self = this;
			picker->PickEntity( [self]( const QString &name ) {
				// the form can be another one by then
				if ( self ) {
					self->Edit( name );
				}
			} );
		} );
	} else if ( field.type == EDITFIELD_COLOR ) {
		colorButton = button( ICON_SETTINGS, "Choose a color" );
		connect( colorButton, &QToolButton::clicked, this, [this]() { ChooseColor(); } );
	} else if ( IsAsset() ) {
		text->setPlaceholderText( "NULL" );
		setAcceptDrops( true );
		const auto choose = [this, button]() {
			QToolButton *b = button( NUM_EDITORICONS, "Choose an asset" );
			b->setText( "..." );
			connect( b, &QToolButton::clicked, this, [this]() {
				const QString chosen = picker->ChooseAsset( field, value );
				if ( !chosen.isEmpty() ) {
					Edit( chosen );
				}
			} );
		};
		const bool parent = field.name == "inherit";
		if ( !parent ) {
			choose();
			showButton = button( ICON_BROWSER, "Show in Asset Browser" );
			connect( showButton, &QToolButton::clicked, this, [this]() { picker->ShowAsset( field, value ); } );
		}
		clearButton = button( ICON_CLEAR, parent ? "Clear parent decl" : "Clear" );
		connect( clearButton, &QToolButton::clicked, this, [this]() { Edit( QString() ); } );
		if ( parent ) {
			choose();
			editButton = button( ICON_EDIT, "Edit parent decl" );
			connect( editButton, &QToolButton::clicked, this, [this]() { picker->EditAsset( field, value ); } );
		}
		for ( QToolButton *b : findChildren<QToolButton *>() ) {
			b->setAutoRaise( false );
		}
	}
}

/*
================
idValueEdit::ApplyFromBrowser
================
*/
void idValueEdit::ApplyFromBrowser() {
	const QString picked = IsAsset() ? picker->PickAsset( field ) : QString();

	if ( !picked.isEmpty() ) {
		Edit( picked );
	}
}

/*
================
idValueEdit::DroppedValue

An empty text if it isn't an asset or doesn't fit
================
*/
QString idValueEdit::DroppedValue( const QMimeData *data ) const {
	return IsAsset() && data->hasFormat( idAssetModel::MIME_TYPE ) ? picker->ValueForAsset( field, QString::fromUtf8( data->data( idAssetModel::MIME_TYPE ) ) ) : QString();
}

/*
================
idValueEdit::dragEnterEvent
================
*/
void idValueEdit::dragEnterEvent( QDragEnterEvent *event ) {
	if ( !DroppedValue( event->mimeData() ).isEmpty() ) {
		event->setDropAction( Qt::CopyAction );
		event->accept();
		dropping = true;
		UpdateValid();
	}
}

/*
================
idValueEdit::dragLeaveEvent
================
*/
void idValueEdit::dragLeaveEvent( QDragLeaveEvent * ) {
	dropping = false;
	UpdateValid();
}

/*
================
idValueEdit::dropEvent
================
*/
void idValueEdit::dropEvent( QDropEvent *event ) {
	const QString dropped = DroppedValue( event->mimeData() );

	dropping = false;
	UpdateValid();
	if ( !dropped.isEmpty() ) {
		event->setDropAction( Qt::CopyAction );
		event->accept();
		// the form can be made again, which has to wait until the drag is over
		QMetaObject::invokeMethod( this, [this, dropped]() { Edit( dropped ); }, Qt::QueuedConnection );
	}
}

/*
================
idValueEdit::TypeName
================
*/
QString idValueEdit::TypeName( const fieldInfo_t &field ) {
	switch ( field.type ) {
		case EDITFIELD_BOOL:	return "bool";
		case EDITFIELD_INT:		return "int";
		case EDITFIELD_FLOAT:	return "float";
		case EDITFIELD_VECTOR:	return "vector";
		case EDITFIELD_ANGLES:	return "angles";
		case EDITFIELD_COLOR:	return "color";
		case EDITFIELD_CHOICE:	return "choice";
		case EDITFIELD_FLAGS:	return "flags";
		case EDITFIELD_CLASS:	return "class";
		case EDITFIELD_MODEL:	return "model";
		case EDITFIELD_FILE:	return field.options.isEmpty() ? QString( "file" ) : field.options.join( " or " ) + " file";
		case EDITFIELD_DECL:	return field.options.isEmpty() ? QString( "decl" ) : field.options.join( " or " );
		default:				return "string";
	}
}

/*
================
idValueEdit::Toggle
================
*/
void idValueEdit::Toggle() {
	if ( check ) {
		check->setFocus();
		check->click();
	}
}

/*
================
idValueEdit::SetModified
================
*/
void idValueEdit::SetModified( bool isModified ) {
	modified = isModified;
	if ( combo || flagsBox ) {
		QPalette palette;
		if ( modified ) {
			palette.setColor( QPalette::ButtonText, idEditorStyle::Color( COLOR_ACCENT_BRIGHT ) );
			palette.setColor( QPalette::Text, idEditorStyle::Color( COLOR_ACCENT_BRIGHT ) );
		}
		( combo ? combo : flagsBox )->setPalette( palette );
	}
	UpdateValid();
}

/*
================
idValueEdit::CreateLineEdit
================
*/
QLineEdit *idValueEdit::CreateLineEdit() {
	QLineEdit *edit = new QLineEdit;

	edit->setAccessibleName( field.name );
	edit->setMinimumWidth( 60 );
	edit->installEventFilter( this );
	connect( edit, &QLineEdit::textEdited, this, [this]() { UpdateValid(); } );
	connect( edit, &QLineEdit::editingFinished, this, [this, edit]() {
		if ( !edit->isModified() ) {
			return;
		}
		edit->setModified( false );
		if ( edit == text ) {
			Edit( edit->text().trimmed() );
		} else {
			Edit( numbers[ 0 ]->text().trimmed() + ' ' + numbers[ 1 ]->text().trimmed() + ' ' + numbers[ 2 ]->text().trimmed() );
		}
	} );
	return edit;
}

/*
================
idValueEdit::Edit
================
*/
void idValueEdit::Edit( const QString &newValue ) {
	if ( newValue != value ) {
		SetValue( newValue );
		if ( onEdited ) {
			onEdited( newValue );
		}
	}
}

/*
================
idValueEdit::Enter
================
*/
void idValueEdit::Enter( const QString &newValue ) {
	if ( text ) {
		text->setText( newValue );
		text->setModified( true );
		Q_EMIT text->editingFinished();
	} else {
		Edit( newValue );
	}
}

/*
================
idValueEdit::SplitNumbers
================
*/
bool idValueEdit::SplitNumbers( const QString &text, QStringList &parts ) {
	parts = text.simplified().split( ' ', Qt::SkipEmptyParts );
	for ( const QString &part : parts ) {
		bool ok;
		part.toDouble( &ok );
		if ( !ok ) {
			return false;
		}
	}
	return parts.size() == 3 || parts.isEmpty();
}

/*
================
idValueEdit::SetValue
================
*/
void idValueEdit::SetValue( const QString &newValue ) {
	value = newValue;
	if ( check ) {
		// the same rule as in the engine: a key without a value is true
		check->setChecked( !value.compare( "true", Qt::CaseInsensitive ) || value.toDouble() != 0.0 );
	} else if ( classBox ) {
		classBox->SetClass( value );
	} else if ( flagsBox ) {
		flagsBox->SetFlags( value );
	} else if ( combo ) {
		const QSignalBlocker blocker( combo );
		int index = combo->findText( value, Qt::MatchFixedString );
		if ( index < 0 ) {
			combo->addItem( value );
			index = combo->count() - 1;
		}
		combo->setCurrentIndex( index );
	} else {
		if ( text->text() != value ) {
			text->setText( value );
			// the start of a path is more useful than its end
			text->setCursorPosition( 0 );
		}
		text->setModified( false );
		if ( numbers[ 0 ] ) {
			// a value that isn't three numbers has to stay possible
			QStringList parts;
			const bool split = SplitNumbers( value, parts );
			const bool hadFocus = text->hasFocus();
			for ( int i = 0; i < 3; i++ ) {
				const QString part = i < parts.size() ? parts[ i ] : QString();
				if ( split && numbers[ i ]->text() != part ) {
					numbers[ i ]->setText( part );
				}
				numbers[ i ]->setModified( false );
				numbers[ i ]->setVisible( split );
				axes[ i ]->setVisible( split );
			}
			text->setVisible( !split );
			setFocusProxy( split ? numbers[ 0 ] : text );
			if ( split && hadFocus ) {
				numbers[ 0 ]->setFocus();
			}
		}
		for ( QToolButton *b : { showButton, clearButton, editButton } ) {
			if ( b ) {
				b->setEnabled( !value.isEmpty() );
			}
		}
		UpdateColor();
		UpdateValid();
	}
}

/*
================
idValueEdit::UpdateValid

Only shows that a number is wrong, the engine reads what it can
================
*/
void idValueEdit::UpdateValid() {
	const bool isNumber = field.type == EDITFIELD_INT || field.type == EDITFIELD_FLOAT;
	const auto show = [this]( QLineEdit *edit, bool number ) {
		bool			ok = true;
		const QString	typed = edit->text().trimmed();
		if ( number && !typed.isEmpty() ) {
			const double parsed = typed.toDouble( &ok );
			if ( ok && field.valueMin < field.valueMax ) {
				ok = parsed >= field.valueMin && parsed <= field.valueMax;
			}
		}
		QPalette palette;
		if ( !ok || modified ) {
			palette.setColor( QPalette::Text, idEditorStyle::Color( ok ? COLOR_ACCENT_BRIGHT : COLOR_ERROR ) );
		}
		if ( dropping ) {
			palette.setColor( QPalette::Base, idEditorStyle::Color( COLOR_ACCENT ) );
			palette.setColor( QPalette::Text, Qt::white );
		}
		edit->setPalette( palette );
	};
	if ( text ) {
		show( text, isNumber );
	}
	for ( QLineEdit *edit : numbers ) {
		if ( edit ) {
			show( edit, true );
		}
	}
}

/*
================
idValueEdit::UpdateColor
================
*/
void idValueEdit::UpdateColor() {
	QStringList parts;

	if ( !colorButton || !SplitNumbers( value, parts ) || parts.isEmpty() ) {
		return;
	}
	const auto channel = [&parts]( int i ) { return qBound( 0.0, parts[ i ].toDouble(), 1.0 ); };
	QPixmap picture( 32, 32 );
	picture.fill( QColor::fromRgbF( channel( 0 ), channel( 1 ), channel( 2 ) ) );
	colorButton->setIcon( QIcon( picture ) );
}

/*
================
idValueEdit::ChooseColor
================
*/
void idValueEdit::ChooseColor() {
	QStringList	parts;
	QColor		start = Qt::white;

	if ( SplitNumbers( value, parts ) && parts.size() == 3 ) {
		start = QColor::fromRgbF( qBound( 0.0, parts[ 0 ].toDouble(), 1.0 ), qBound( 0.0, parts[ 1 ].toDouble(), 1.0 ), qBound( 0.0, parts[ 2 ].toDouble(), 1.0 ) );
	}
	const QColor color = QColorDialog::getColor( start, this );
	if ( color.isValid() ) {
		const auto number = []( double channel ) { return QString::number( qRound( channel * 1000.0 ) / 1000.0 ); };
		Edit( number( color.redF() ) + ' ' + number( color.greenF() ) + ' ' + number( color.blueF() ) );
	}
}

/*
================
idValueEdit::CreateCompleter

Only when it's needed, because a form can have a lot of fields and a project a lot of assets
================
*/
void idValueEdit::CreateCompleter() {
	const QStringList names = picker->AssetNames( field );

	if ( names.isEmpty() ) {
		return;
	}
	QCompleter *completer = new QCompleter( names, text );
	completer->setCaseSensitivity( Qt::CaseInsensitive );
	completer->setFilterMode( Qt::MatchContains );
	// setCompleter leaves the old one alone if it isn't its own
	delete text->completer();
	text->setCompleter( completer );
}

/*
================
idValueEdit::eventFilter
================
*/
bool idValueEdit::eventFilter( QObject *object, QEvent *event ) {
	if ( event->type() == QEvent::FocusIn && onFocus ) {
		onFocus();
	}
	if ( object == check || object == classBox || object == flagsBox ) {
		return false;
	}
	if ( object == combo ) {
		if ( event->type() == QEvent::Wheel && !combo->hasFocus() ) {
			// scrolls the form instead of changing the value
			event->ignore();
			return true;
		}
		return false;
	}

	QLineEdit *edit = static_cast<QLineEdit *>( object );
	if ( event->type() == QEvent::ShortcutOverride && !edit->isModified() ) {
		// the last change of the decl is undone, unless something was typed here
		const QKeyEvent *key = static_cast<QKeyEvent *>( event );
		if ( key->matches( QKeySequence::Undo ) || key->matches( QKeySequence::Redo ) ) {
			event->ignore();
			return true;
		}
	} else if ( event->type() == QEvent::KeyPress && static_cast<QKeyEvent *>( event )->key() == Qt::Key_Escape && edit->isModified() ) {
		SetValue( value );
		return true;
	} else if ( event->type() == QEvent::ContextMenu && onMenu ) {
		QMenu *menu = edit->createStandardContextMenu();
		menu->setAttribute( Qt::WA_DeleteOnClose );
		menu->addSeparator();
		onMenu( *menu );
		menu->popup( static_cast<QContextMenuEvent *>( event )->globalPos() );
		return true;
	} else if ( event->type() == QEvent::FocusIn && edit == text && clearButton ) {
		CreateCompleter();
	}
	return false;
}
