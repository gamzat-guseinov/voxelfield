/* Android: OpenGL ES 2 не знает старых функций OpenGL 1.x (glBegin, списки, матрицы, туман).
   Игра зовёт их как раньше, а gles_compat.c выполняет их на шейдерах ES 2. Включать после SDL_opengl.h. */
#ifndef GLES_COMPAT_H
#define GLES_COMPAT_H
#ifdef __ANDROID__
#define glEnable              vf_glEnable
#define glDisable             vf_glDisable
#define glMatrixMode          vf_glMatrixMode
#define glLoadIdentity        vf_glLoadIdentity
#define glLoadMatrixf         vf_glLoadMatrixf
#define glFogi                vf_glFogi
#define glFogf                vf_glFogf
#define glFogfv               vf_glFogfv
#define glClipPlane           vf_glClipPlane
#define glEnableClientState   vf_glEnableClientState
#define glDisableClientState  vf_glDisableClientState
#define glVertexPointer       vf_glVertexPointer
#define glColorPointer        vf_glColorPointer
#define glDrawArrays          vf_glDrawArrays
#define glBegin               vf_glBegin
#define glEnd                 vf_glEnd
#define glVertex2f            vf_glVertex2f
#define glTexCoord2f          vf_glTexCoord2f
#define glColor4f             vf_glColor4f
#define glNewList             vf_glNewList
#define glEndList             vf_glEndList
#define glCallList            vf_glCallList
#define glGenLists            vf_glGenLists
#define glDeleteLists         vf_glDeleteLists
#endif
#endif
