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
#include "tools/editor/LevelPanel.h"
#include "tools/editor/LevelTree.h"
#include "tools/editor/LevelView.h"

class QComboBox;
class QHBoxLayout;
class QMimeData;
class QScrollArea;
class QSplitter;
class QStackedWidget;
class QTimer;
class idCheckPanel;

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
							idLevelEditor( const asset_t &levelAsset, const QString &projectContent, idAssetPicker *assetPicker );
	virtual					~idLevelEditor();

	static bool				CanOpen( const asset_t &asset );

	virtual bool			Load() override;
	virtual void			Refresh( const asset_t *newAsset ) override;
	virtual QString			Title() const override;
	virtual QString			WindowType() const override { return "level"; }
	virtual const asset_t &	Asset() const override { return asset; }
	virtual QUndoStack &	Undo() override { return undo; }
	virtual saveResult_t	Save( const QString &projectContent, bool force, QString &error ) override;
	virtual bool			SaveCopy( const QString &folder, QString &error ) override;
							// from the 3D view of a level. A prefab can't be played alone
	virtual QString			PlayFrom() override;

	std::function<void()>	onSave;

							// what the views and their keys use
	void					Select( const levelView_t &view, float x, float y, selectChange_t change, bool next );
	void					DoubleClick( const levelView_t &view, float x, float y );
	void					SelectionChanged();
	void					SetMode( selectMode_t mode );
	void					EndMove( const QString &action = "Move" );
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
							// for something that can't be done in only one copy of a prefab. The views say it too
	void					RefuseOverride( const QString &text );
	void					ShowView( int type, bool show );

							// The create tool. A click makes something that only has a place, everything else needs a box first
	void					SetCreating( bool create );
	bool					HasCreateTool() const;
	void					ClickCreate( const levelView_t &view, float x, float y );
	void					FinishCreate();

	void					Delete();
	void					Duplicate();
	bool					Copy();
	void					Paste();
	void					Flip();
	void					Mirror( int axis );
							// The clip tool. It starts with both sides, and the next steps are for only one of them
	void					NextClip();
	void					SetClip( levelClip_t clip );
	void					FinishClip();
							// what the handles do
	void					SetTransform( levelTransform_t transform );
	void					UseMeshTool( levelMeshTool_t tool );
	void					RebuildShapes();

							// The paint tool puts the material on every face that is clicked
	void					SetPainting( bool paint );
	void					ClickPaint( const levelView_t &view, float x, float y, Qt::KeyboardModifiers modifiers );
							// these are for the selection
	void					ApplyMaterial();
	void					SetTextureValue( int which, double value );
	void					UseTextureTool( levelTextureTool_t tool );

							// what the tree does
	bool					SelectPaths( const QList<QByteArray> &paths );
	void					OpenPath( const QByteArray &path );
							// the selected prefab, or the one that something was selected in from outside
	void					EnterSelected();
	void					SetTreeState( const QByteArray &path, int flag, bool enable );
	void					HideSelection();
	void					ShowAll();
							// asks for the file of a new prefab
	void					AskMakePrefab();
	bool					MakePrefab( const QString &fileName );
	void					Collapse();
	void					ResetOverrides();

							// The next click chooses an entity, and this gets its name
	void					PickEntity( const std::function<void( const QString &name )> &picked );
	bool					IsPicking() const { return onPicked != NULL; }
	void					ClickEntity( const levelView_t &view, float x, float y );

							// an asset from the browser
	static bool				CanDrop( const QMimeData *data );
	void					Drop( const QMimeData *data, const levelView_t &view, float x, float y );

							// These change the block that is selected. They return false if nothing has changed
	bool					ReplaceBlock( QByteArray text, const QString &action );
	bool					ChangeShape( const QByteArray &shape );
	bool					Rename( const QString &name );
							// changes the selection in one copy of a prefab
	bool					ChangeCopy( const QByteArray &values );
							// if changes in the open prefab are for all copies or for one
	void					SetOverriding( bool enable );
							// for one of the views
	void					SetShowSpecial( int type, bool enable );
	void					SetShowCollision( int type, bool enable );
							// one of idLevelEngine::GetNavigation, or empty
	void					SetNavigation( int type, const QString &name );
							// one of those that the panel lists
	void					ShowProblem( int index );
							// what the 3D view shows, see idLevelEngine::GetViewMode
	void					SetViewMode( int mode );
							// for the number keys with Alt. Returns false if the key has none
	bool					SetViewModeForKey( int key );
	QByteArray				Text( int file ) const;

							// for the command that is in the list of steps
	bool					Replace( const QList<levelChange_t> &changes, bool forward );

	idEngineLevel *			level;

	// for the self test
	idLevelWindow *			window;				// NULL without a graphics card
	idLevelView *			views[NUM_LEVELVIEWS];
	QToolButton *			modeButtons[NUM_SELECTMODES];
	QToolButton *			viewButtons[NUM_LEVELVIEWS];
	QToolButton *			clipButton;
	QToolButton *			paintButton;
	QToolButton *			transformButton;
	QAction *				transformActions[NUM_TRANSFORMS];
	QAction *				mirrorActions[3];
	QToolButton *			snapButton;
	QToolButton *			gridButton;
	QToolButton *			lightButton;
	QToolButton *			createButton;
	QComboBox *				gridBox;
	QLabel *				status;
	QLabel *				hint;
	idLevelTree *			tree;
	idCheckPanel *			check;
	QToolButton *			checkButton;
	idCreatePanel *			create;
	idLevelProperties *		properties;
	idMeshPanel *			meshTools;
	idTexturePanel *		textures;
	QList<QToolButton *>	path;				// the prefabs that are open
	QToolButton *			editButton;			// beside them, for which copies changes are
	QToolButton *			overrideButton;
	idLevelPane *			panes[NUM_LEVELVIEWS];
	QAction *				specialActions[NUM_LEVELVIEWS];
	QAction *				collisionActions[NUM_LEVELVIEWS];
	QList<QAction *>		navigationActions[NUM_LEVELVIEWS];	// one for each size of characters
	QString					navigation;				// the size, the same in all views
	QTimer *				layerTimer;				// until collision and navigation are made again
	int						layerDelay;
	QList<QAction *>		viewModeActions;		// of the 3D view, in the order of idLevelEngine::GetViewMode
	bool					isRefused;			// the panes show that, until something else happens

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

	void					UpdateLayers();
	void					LayersChanged( int delay );
	qint64					flyTime;

	idLevelPicker			picker;
	std::function<void( const QString &name )>	onPicked;

	QToolButton *			saveButton;
	QToolButton *			undoButton;
	QToolButton *			redoButton;
	QHBoxLayout *			pathLayout;
	QSplitter *				rows[2];
	QSplitter *				sides;				// the views, and the panel beside them
	QSplitter *				column;				// the tree above the panels
	QStackedWidget *		panels;
	QScrollArea *			toolPage;			// the mesh tools and the textures
	QString					pathText;

	QWidget *				CreateToolBar();
	void					CreateViews();
	void					CreateViewModes( QMenu *menu );
	void					ShowViewMode();
	void					Changed();
	void					UpdatePath();
	void					UpdatePanel();
	void					FindFiles();
							// Does something that makes edits as one step. Without a hint, the engine says why it didn't work
	bool					Change( const std::function<bool( idLevelEditVisitor &visitor )> &make, const QString &action, const QString &failHint = QString() );
							// the same without a check if changes are only for one copy
	bool					MakeChange( const std::function<bool( idLevelEditVisitor &visitor )> &make, const QString &action, const QString &failHint = QString() );
							// why the selection can't be deleted or duplicated
	QString					FailHint( const QString &action ) const;
	void					UpdateModeButtons();
	void					Push( const QList<levelChange_t> &changes, const QString &action );
	QString					Name() const;
	static bool				ReadFile( const QString &path, QByteArray &text );
	static bool				StartGraphics();
	void					SaveSettings() const;
};

#endif /* !__LEVELEDITOR_H__ */
