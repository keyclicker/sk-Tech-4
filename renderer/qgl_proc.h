/*
===========================================================================

Doom 3 GPL Source Code
Copyright (C) 1999-2011 id Software LLC, a ZeniMax Media company. 

This file is part of the Doom 3 GPL Source Code (?Doom 3 Source Code?).  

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

/*
** QGL_PROC.H
**
** Every OpenGL function the renderer calls. Define QGLPROC( name, type,
** args ) before including this, and QGLPROC_EXT for the ones that need an
** extension if they need another treatment. There is no include guard.
**
** The idea and the core signatures are from dhewm3,
** https://github.com/dhewm/dhewm3
*/

#ifndef QGLPROC
	#error "define QGLPROC before including this file"
#endif

#ifndef QGLPROC_EXT
	#define QGLPROC_EXT QGLPROC
#endif

QGLPROC( glAlphaFunc, void, ( GLenum func, GLclampf ref ) )
QGLPROC( glArrayElement, void, ( GLint i ) )
QGLPROC( glBegin, void, ( GLenum mode ) )
QGLPROC( glBindTexture, void, ( GLenum target, GLuint texture ) )
QGLPROC( glBlendFunc, void, ( GLenum sfactor, GLenum dfactor ) )
QGLPROC( glClear, void, ( GLbitfield mask ) )
QGLPROC( glClearColor, void, ( GLclampf red, GLclampf green, GLclampf blue, GLclampf alpha ) )
QGLPROC( glClearDepth, void, ( GLclampd depth ) )
QGLPROC( glClearStencil, void, ( GLint s ) )
QGLPROC( glColor3f, void, ( GLfloat red, GLfloat green, GLfloat blue ) )
QGLPROC( glColor3fv, void, ( const GLfloat *v ) )
QGLPROC( glColor3ubv, void, ( const GLubyte *v ) )
QGLPROC( glColor4f, void, ( GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha ) )
QGLPROC( glColor4fv, void, ( const GLfloat *v ) )
QGLPROC( glColor4ubv, void, ( const GLubyte *v ) )
QGLPROC( glColorMask, void, ( GLboolean red, GLboolean green, GLboolean blue, GLboolean alpha ) )
QGLPROC( glColorPointer, void, ( GLint size, GLenum type, GLsizei stride, const GLvoid *pointer ) )
QGLPROC( glCopyTexImage2D, void, ( GLenum target, GLint level, GLenum internalFormat, GLint x, GLint y, GLsizei width, GLsizei height, GLint border ) )
QGLPROC( glCopyTexSubImage2D, void, ( GLenum target, GLint level, GLint xoffset, GLint yoffset, GLint x, GLint y, GLsizei width, GLsizei height ) )
QGLPROC( glCullFace, void, ( GLenum mode ) )
QGLPROC( glDeleteTextures, void, ( GLsizei n, const GLuint *textures ) )
QGLPROC( glDepthFunc, void, ( GLenum func ) )
QGLPROC( glDepthMask, void, ( GLboolean flag ) )
QGLPROC( glDepthRange, void, ( GLclampd zNear, GLclampd zFar ) )
QGLPROC( glDisable, void, ( GLenum cap ) )
QGLPROC( glDisableClientState, void, ( GLenum array ) )
QGLPROC( glDrawBuffer, void, ( GLenum mode ) )
QGLPROC( glDrawElements, void, ( GLenum mode, GLsizei count, GLenum type, const GLvoid *indices ) )
QGLPROC( glDrawPixels, void, ( GLsizei width, GLsizei height, GLenum format, GLenum type, const GLvoid *pixels ) )
QGLPROC( glEnable, void, ( GLenum cap ) )
QGLPROC( glEnableClientState, void, ( GLenum array ) )
QGLPROC( glEnd, void, ( void ) )
QGLPROC( glFinish, void, ( void ) )
QGLPROC( glFlush, void, ( void ) )
QGLPROC( glGenTextures, void, ( GLsizei n, GLuint *textures ) )
QGLPROC( glGetError, GLenum, ( void ) )
QGLPROC( glGetFloatv, void, ( GLenum pname, GLfloat *params ) )
QGLPROC( glGetIntegerv, void, ( GLenum pname, GLint *params ) )
QGLPROC( glGetString, const GLubyte *, ( GLenum name ) )
QGLPROC( glGetTexImage, void, ( GLenum target, GLint level, GLenum format, GLenum type, GLvoid *pixels ) )
QGLPROC( glLineWidth, void, ( GLfloat width ) )
QGLPROC( glLoadIdentity, void, ( void ) )
QGLPROC( glLoadMatrixf, void, ( const GLfloat *m ) )
QGLPROC( glMatrixMode, void, ( GLenum mode ) )
QGLPROC( glNormalPointer, void, ( GLenum type, GLsizei stride, const GLvoid *pointer ) )
QGLPROC( glOrtho, void, ( GLdouble left, GLdouble right, GLdouble bottom, GLdouble top, GLdouble zNear, GLdouble zFar ) )
QGLPROC( glPixelStorei, void, ( GLenum pname, GLint param ) )
QGLPROC( glPixelZoom, void, ( GLfloat xfactor, GLfloat yfactor ) )
QGLPROC( glPointSize, void, ( GLfloat size ) )
QGLPROC( glPolygonMode, void, ( GLenum face, GLenum mode ) )
QGLPROC( glPolygonOffset, void, ( GLfloat factor, GLfloat units ) )
QGLPROC( glPopAttrib, void, ( void ) )
QGLPROC( glPopMatrix, void, ( void ) )
QGLPROC( glPrioritizeTextures, void, ( GLsizei n, const GLuint *textures, const GLclampf *priorities ) )
QGLPROC( glPushAttrib, void, ( GLbitfield mask ) )
QGLPROC( glPushMatrix, void, ( void ) )
QGLPROC( glRasterPos2f, void, ( GLfloat x, GLfloat y ) )
QGLPROC( glReadBuffer, void, ( GLenum mode ) )
QGLPROC( glReadPixels, void, ( GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLenum type, GLvoid *pixels ) )
QGLPROC( glScissor, void, ( GLint x, GLint y, GLsizei width, GLsizei height ) )
QGLPROC( glShadeModel, void, ( GLenum mode ) )
QGLPROC( glStencilFunc, void, ( GLenum func, GLint ref, GLuint mask ) )
QGLPROC( glStencilMask, void, ( GLuint mask ) )
QGLPROC( glStencilOp, void, ( GLenum fail, GLenum zfail, GLenum zpass ) )
QGLPROC( glTexCoord2f, void, ( GLfloat s, GLfloat t ) )
QGLPROC( glTexCoord2fv, void, ( const GLfloat *v ) )
QGLPROC( glTexCoordPointer, void, ( GLint size, GLenum type, GLsizei stride, const GLvoid *pointer ) )
QGLPROC( glTexEnvfv, void, ( GLenum target, GLenum pname, const GLfloat *params ) )
QGLPROC( glTexEnvi, void, ( GLenum target, GLenum pname, GLint param ) )
QGLPROC( glTexGenf, void, ( GLenum coord, GLenum pname, GLfloat param ) )
QGLPROC( glTexGenfv, void, ( GLenum coord, GLenum pname, const GLfloat *params ) )
QGLPROC( glTexImage2D, void, ( GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLint border, GLenum format, GLenum type, const GLvoid *pixels ) )
QGLPROC( glTexParameterf, void, ( GLenum target, GLenum pname, GLfloat param ) )
QGLPROC( glTexParameterfv, void, ( GLenum target, GLenum pname, const GLfloat *params ) )
QGLPROC( glTexParameteri, void, ( GLenum target, GLenum pname, GLint param ) )
QGLPROC( glTexSubImage2D, void, ( GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width, GLsizei height, GLenum format, GLenum type, const GLvoid *pixels ) )
QGLPROC( glVertex2f, void, ( GLfloat x, GLfloat y ) )
QGLPROC( glVertex3f, void, ( GLfloat x, GLfloat y, GLfloat z ) )
QGLPROC( glVertex3fv, void, ( const GLfloat *v ) )
QGLPROC( glVertexPointer, void, ( GLint size, GLenum type, GLsizei stride, const GLvoid *pointer ) )
QGLPROC( glViewport, void, ( GLint x, GLint y, GLsizei width, GLsizei height ) )

// extensions, looked up by R_CheckPortableExtensions
QGLPROC_EXT( glActiveStencilFaceEXT, void, ( GLenum face ) )
QGLPROC_EXT( glActiveTextureARB, void, ( GLenum texture ) )
QGLPROC_EXT( glBindBufferARB, void, ( GLenum target, GLuint buffer ) )
QGLPROC_EXT( glBindProgramARB, void, ( GLenum target, GLuint program ) )
QGLPROC_EXT( glBufferDataARB, void, ( GLenum target, GLsizeiptrARB size, const GLvoid *data, GLenum usage ) )
QGLPROC_EXT( glBufferSubDataARB, void, ( GLenum target, GLintptrARB offset, GLsizeiptrARB size, const GLvoid *data ) )
QGLPROC_EXT( glClientActiveTextureARB, void, ( GLenum texture ) )
QGLPROC_EXT( glColorTableEXT, void, ( GLenum target, GLenum internalFormat, GLsizei width, GLenum format, GLenum type, const GLvoid *table ) )
QGLPROC_EXT( glCompressedTexImage2DARB, void, ( GLenum target, GLint level, GLenum internalformat, GLsizei width, GLsizei height, GLint border, GLsizei imageSize, const GLvoid *data ) )
QGLPROC_EXT( glDeleteBuffersARB, void, ( GLsizei n, const GLuint *buffers ) )
QGLPROC_EXT( glDepthBoundsEXT, void, ( GLclampd zmin, GLclampd zmax ) )
QGLPROC_EXT( glDisableVertexAttribArrayARB, void, ( GLuint index ) )
QGLPROC_EXT( glEnableVertexAttribArrayARB, void, ( GLuint index ) )
QGLPROC_EXT( glGenBuffersARB, void, ( GLsizei n, GLuint *buffers ) )
QGLPROC_EXT( glGenProgramsARB, void, ( GLsizei n, GLuint *programs ) )
QGLPROC_EXT( glGetCompressedTexImageARB, void, ( GLenum target, GLint level, GLvoid *img ) )
QGLPROC_EXT( glMultiTexCoord2fARB, void, ( GLenum target, GLfloat s, GLfloat t ) )
QGLPROC_EXT( glMultiTexCoord2fvARB, void, ( GLenum target, const GLfloat *v ) )
QGLPROC_EXT( glProgramEnvParameter4fvARB, void, ( GLenum target, GLuint index, const GLfloat *params ) )
QGLPROC_EXT( glProgramLocalParameter4fvARB, void, ( GLenum target, GLuint index, const GLfloat *params ) )
QGLPROC_EXT( glProgramStringARB, void, ( GLenum target, GLenum format, GLsizei len, const GLvoid *string ) )
QGLPROC_EXT( glStencilFuncSeparateATI, void, ( GLenum frontfunc, GLenum backfunc, GLint ref, GLuint mask ) )
QGLPROC_EXT( glStencilOpSeparateATI, void, ( GLenum face, GLenum sfail, GLenum dpfail, GLenum dppass ) )
QGLPROC_EXT( glTexImage3D, void, ( GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLsizei depth, GLint border, GLenum format, GLenum type, const GLvoid *pixels ) )
QGLPROC_EXT( glVertexAttribPointerARB, void, ( GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const GLvoid *pointer ) )

#undef QGLPROC
#undef QGLPROC_EXT
