/* GTK - The GIMP Toolkit
 * gtkqtfiledialog.h: Qt's file dialog in place of GtkFileChooserDialog
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.	 See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef __GTK_QT_FILE_DIALOG_H__
#define __GTK_QT_FILE_DIALOG_H__

#include "gtkfilechooserdialog.h"
#include "gtkfilechooserprivate.h"
#include "gtkfilefilter.h"

G_BEGIN_DECLS

/* The GtkFileChooser of a GtkFileChooserDialog: the delegate's, with the
 * answer of Qt's dialog when there is one. */
void     _gtk_qt_file_dialog_iface_init    (GtkFileChooserIface  *iface);

/* Each does its work and returns TRUE if DIALOG is, or can be, Qt's; if not,
 * the caller goes on with GTK's. CHOOSER is the GtkFileChooserWidget in it. */
gboolean _gtk_qt_file_dialog_show          (GtkWidget            *dialog,
                                            GtkWidget            *chooser,
                                            void                (*show_gtk) (GtkWidget *dialog));
gboolean _gtk_qt_file_dialog_hide          (GtkWidget            *dialog);
gboolean _gtk_qt_file_dialog_present       (GtkWindow            *window);

/* Whether the response being emitted is Qt's answer */
gboolean _gtk_qt_file_dialog_is_responding (GtkFileChooserDialog *dialog);

/* In gtkfilefilter.c: the rules of FILTER, as "g" and a pattern or "m" and a
 * MIME type; NULL if a rule is a function of the application. */
gchar  **_gtk_file_filter_describe         (GtkFileFilter        *filter);

G_END_DECLS

#endif /* __GTK_QT_FILE_DIALOG_H__ */
