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


#ifndef __LEVELEDITOR_H__
#define __LEVELEDITOR_H__

#include <QtCore/QElapsedTimer>

#include "tools/editor/DeclEditor.h"
#include "tools/editor/LevelView.h"

class QComboBox;
class QHBoxLayout;
class QSplitter;
class QTimer;

// Replaces a part of a file. The positions of several ones are those before the first one was done
typedef struct levelChange_s {
	int						file;
	int						start;
	QByteArray				before;
	QByteArray				after;
} levelChange_t;

/*
===============================================================================

	Edits a level or a prefab in a 3D view and in flat views.

	The files with all prefabs belong to it, and saving writes the ones that were
	changed. Like in the decl editor, a change only replaces a part of the text.

===============================================================================
*/

class idLevelEditor : public idAssetEditor {
public:
							idLevelEditor( const asset_t &levelAsset, const QString &projectContent );
	virtual					~idLevelEditor();

	static bool				CanOpen( const asset_t &asset );

	virtual bool			Load() override;
	virtual void			Refresh( const asset_t *newAsset ) override;
	virtual QString			Title() const override;
	virtual QString			WindowType() const override { return "level"; }
	virtual const asset_t &	Asset() const override { return asset; }
	virtual QUndoStack &	Undo() override { return undo; }
	virtual saveResult_t	Save( const QString &projectContent, bool force, QString &error ) override;

	std::function<void()>	onSave;

							// what the views and their keys use
	void					Select( const levelView_t &view, float x, float y, selectChange_t change, bool next );
	void					DoubleClick( const levelView_t &view, float x, float y );
	void					SelectionChanged();
	void					SetMode( selectMode_t mode );
	void					EndMove();
	void					Move( const float distance[3] );
							// clears the selection, or leaves the prefab if there is none
	void					Escape();
	void					Frame();
	void					ChangeGrid( int direction );
	float					Grid() const;
	float					SnapGrid() const;	// 0 if snapping is off
	bool					ShowsGrid() const;
	int						Time() const { return (int)clock.elapsed() + 1; }
	void					StartFlying();
	void					UpdateViews();
	void					ShowHint( const QString &text );
	void					ShowView( int type, bool show );

							// for the command that is in the list of steps
	bool					Replace( const QList<levelChange_t> &changes, bool forward );

	idEngineLevel *			level;

	// for the self test
	idLevelWindow *			window;				// NULL without a graphics card
	idLevelView *			views[NUM_LEVELVIEWS];
	QToolButton *			modeButtons[NUM_SELECTMODES];
	QToolButton *			viewButtons[NUM_LEVELVIEWS];
	QToolButton *			snapButton;
	QToolButton *			gridButton;
	QToolButton *			lightButton;
	QComboBox *				gridBox;
	QLabel *				status;
	QList<QToolButton *>	path;				// the prefabs that are open

private:
	typedef struct levelFileState_s {
		QString				name;
		QByteArray			saved;				// what is in the file
		bool				inProject;
	} levelFileState_t;

	asset_t					asset;
	QString					content;
	QUndoStack				undo;
	QList<levelFileState_t>	files;				// the same ones as in the engine
	QElapsedTimer			clock;
	QTimer *				flyTimer;
	qint64					flyTime;

	QToolButton *			saveButton;
	QToolButton *			undoButton;
	QToolButton *			redoButton;
	QHBoxLayout *			pathLayout;
	QLabel *				copies;
	QLabel *				hint;
	QSplitter *				rows[2];
	QWidget *				panes[NUM_LEVELVIEWS];
	QString					pathText;

	QWidget *				CreateToolBar();
	void					CreateViews();
	void					Changed();
	void					UpdatePath();
	QByteArray				Text( int file ) const;
	void					FindFiles();
	void					Push( const QList<levelChange_t> &changes, const QString &action );
	QString					Name() const;
	static bool				ReadFile( const QString &path, QByteArray &text );
	static bool				StartGraphics();
	void					SaveSettings() const;
};

#endif /* !__LEVELEDITOR_H__ */
