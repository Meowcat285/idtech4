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

#ifndef __TABLEEDITOR_H__
#define __TABLEEDITOR_H__

#include "tools/editor/CurveView.h"
#include "tools/editor/DeclEditor.h"

class QLineEdit;
class QVBoxLayout;
class idPropertyLabel;

/*
===============================================================================

	Edits a table: its curve, its properties and the places of the selected points.

===============================================================================
*/

class idTableEditor : public idDocumentEditor {
public:
							idTableEditor( const asset_t &asset, idAssetPicker *picker );
	virtual					~idTableEditor();

	virtual bool			Load() override;
	virtual void			Refresh( const asset_t *asset ) override;
	virtual QString			Title() const override;

							// the buttons of the toolbar. The first one gets the place for a list
	std::function<void( QWidget *button )>	onOpen;
	std::function<void()>	onSave;

	// for the self test
	idCurveView *			view;
	idDeclForm *			form;
	QList<QLineEdit *>		pointFields;		// x and y of each selected point

private:
	QToolButton *			saveButton;
	QToolButton *			undoButton;
	QToolButton *			redoButton;
	QLabel *				status;
	QWidget *				selectionPanel;
	idPropertyLabel *		selectionLabel;
	QToolButton *			selectionCount;
	QWidget *				selectionList;
	QList<int>				selectionIds;		// the ones that have fields
	bool					unfolded;

	QWidget *				CreateToolBar();
	QWidget *				CreateSelection();
	void					Changed();
	void					UpdateButtons();
	void					UpdateSelection();
	void					AddPoint( const QPointF &position );
	void					MovePoints( const QList<curvePoint_t> &moved );
	void					RemovePoints( QList<int> ids );
	void					FieldEdited( int index );
	static QString			PointText( double x, double y );
};

#endif /* !__TABLEEDITOR_H__ */
