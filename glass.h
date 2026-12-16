/* стёкла: отдельный список панелей поверх кубиков. Их можно разбить без перестройки мира -
 * это первый разрушаемый объект игры. */
#ifndef GLASS_H
#define GLASS_H
#include "common.h"

#define MAX_GLASS 3000
typedef struct { float x0, y0, z0, x1, y1, z1; int alive; } Pane;   /* мир: y вверх */
extern Pane g_glass[MAX_GLASS];
extern int g_glass_count;

void glass_clear(void);
void glass_add(float x0, float y0, float z0, float x1, float y1, float z1);
void glass_detect(void);        /* застеклить оконные проёмы; после постройки кубиков */
void glass_cut(int want);      /* прорезать окна в тонких стенах, пока стёкол меньше want */
void glass_booths(int want);   /* перегородки с окном на ровных свободных местах */
void glass_restore(void);       /* новый матч: все стёкла целы */
int glass_overlap(float x0, float y0, float z0, float x1, float y1, float z1);
/* первое целое стекло на луче ближе maxt: номер панели или -1 */
int glass_ray(V3 o, V3 d, float maxt, float *t);
#endif
