#ifndef REACTION_CLASSACT_COMPAT_H
#define REACTION_CLASSACT_COMPAT_H

/* Clean-room ClassAct 2.0 / 3.3 compatibility macros (maps onto ReAction OS 3.2) */
#ifndef CL_PopCycle
#define CL_PopCycle   "gadgets/popcycle.gadget"
#endif
#ifndef PopCycleObject
#define PopCycleObject NewObject(NULL, "gadgets/chooser.gadget",
#endif
#ifndef CA_OpenWindow
#define CA_OpenWindow(win)        ((struct Window *)DoMethod((Object *)(win), WM_OPEN))
#endif
#ifndef CA_CloseWindow
#define CA_CloseWindow(win)       DoMethod((Object *)(win), WM_CLOSE)
#endif
#ifndef CA_HandleInput
#define CA_HandleInput(win, code) DoMethod((Object *)(win), WM_HANDLEINPUT, (code))
#endif

#endif /* REACTION_CLASSACT_COMPAT_H */
