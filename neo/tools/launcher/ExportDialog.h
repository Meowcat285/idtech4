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

#ifndef __EXPORTDIALOG_H__
#define __EXPORTDIALOG_H__

#include <QtWidgets/QDialog>

#include "tools/launcher/Export.h"

class QLabel;
class QLineEdit;
class QPushButton;
class QRadioButton;

/*
===============================================================================

	Asks where to and for what a project should be exported, and exports it.

===============================================================================
*/

class idExportDialog : public QDialog {
public:
							idExportDialog( const QString &name, const QString &file, const QString &program, QWidget *parent );

	virtual void			accept() override;

	QLineEdit *				locationEdit;
	QRadioButton *			testButton;

private:
	QString					projectName;
	QString					projectFile;
	QString					engineProgram;
	QRadioButton *			shippingButton;
	QLabel *				message;
	QPushButton *			exportButton;

	QString					Location() const;
	exportType_t			Type() const;
	void					Browse();
	void					UpdateState();
	bool					RunWithProgress( const exportJob_t &job );
	void					ShowResult( const exportJob_t &job );
};

#endif /* !__EXPORTDIALOG_H__ */
