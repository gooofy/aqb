#include <stddef.h>
#include <string.h>
#include <stdio.h>

#include "amigasupport.h"

#include <exec/memory.h>
#include <exec/execbase.h>

#include <clib/exec_protos.h>
#include <clib/dos_protos.h>

#include <inline/exec.h>
#include <inline/dos.h>
#include <inline/intuition.h>

extern struct ExecBase      *SysBase;
extern struct DOSBase       *DOSBase;

/*
 * ASUP_create_port, ASUP_delete_port, ASUP_create_ext_io and ASUP_delete_ext_io:
 * from ports.c and iorequests.c in src/alib of lxa.
 *
 * Copyright (C) 2027 by G. Bartsch. Licensed under the MIT License.
 */

struct MsgPort *ASUP_create_port(STRPTR name, LONG pri)
{
    BYTE signal = AllocSignal(-1);
    struct MsgPort *port;

    if (signal == -1)
        return NULL;
    port = AllocMem(sizeof(*port), MEMF_PUBLIC | MEMF_CLEAR);
    if (!port)
    {
        FreeSignal(signal);
        return NULL;
    }
    /* mp_Flags: PA_SIGNAL is 0 */
    port->mp_Node.ln_Type = NT_MSGPORT;
    port->mp_Node.ln_Name = (char *)name;
    port->mp_Node.ln_Pri  = pri;
    port->mp_SigBit       = signal;
    port->mp_SigTask      = FindTask(NULL);
    NEWLIST(&port->mp_MsgList);
    if (name)
        AddPort(port);
    return port;
}

void ASUP_delete_port(struct MsgPort *port)
{
    if (!port)
        return;
    if (port->mp_Node.ln_Name)
        RemPort(port);
    FreeSignal(port->mp_SigBit);
    FreeMem(port, sizeof(*port));
}

struct IORequest *ASUP_create_ext_io(CONST struct MsgPort *port, LONG io_size)
{
    struct IORequest *req;

    if (!port)
        return NULL;
    req = AllocMem(io_size, MEMF_PUBLIC | MEMF_CLEAR);
    if (!req)
        return NULL;
    /* unlike lxa's iorequests.c: CheckIO() says done for a request that was never
     * sent, as for one of exec's CreateIORequest() */
    req->io_Message.mn_Node.ln_Type = NT_REPLYMSG;
    req->io_Message.mn_ReplyPort    = (struct MsgPort *)port;
    req->io_Message.mn_Length       = io_size;    /* for ASUP_delete_ext_io() */
    return req;
}

void ASUP_delete_ext_io(struct IORequest *io)
{
    if (io)
        FreeMem(io, io->io_Message.mn_Length);
}

struct DosPacket *ASUP_AllocDosPacket(void)
{
    struct StandardPacket *sp = AllocVec(sizeof(struct StandardPacket), MEMF_CLEAR);

    if (sp == NULL)
        return NULL;

    sp->sp_Pkt.dp_Link         = &sp->sp_Msg;
    sp->sp_Msg.mn_Node.ln_Name = (char *)&sp->sp_Pkt;

    return &sp->sp_Pkt;
}

void ASUP_SendPkt(struct DosPacket *dp, struct MsgPort *port, struct MsgPort *replyport)
{
    dp->dp_Port               = replyport;
    dp->dp_Link->mn_ReplyPort = replyport;

    PutMsg(port, dp->dp_Link);
}

struct DosPacket *ASUP_WaitPkt(struct MsgPort *msgPort)
{
    struct Message   *msg = NULL;

	while ((msg = GetMsg(msgPort)) == NULL)
	{
		Wait(1 << msgPort->mp_SigBit);
	}

    return (struct DosPacket *)msg->mn_Node.ln_Name;
}

void ASUP_FreePkt(struct DosPacket *dp)
{
	BYTE *p = (BYTE*) dp;
	p -= offsetof (struct StandardPacket, sp_Pkt);

    FreeVec(p);
}

LONG ASUP_DoPkt(LONG *res2, struct MsgPort *port, LONG action, LONG arg1, LONG arg2, LONG arg3, LONG arg4, LONG arg5, LONG arg6, LONG arg7)
{
    struct Process *me = (struct Process *)FindTask(NULL);

    if (port == NULL)
		return FALSE;

    struct DosPacket *dp = ASUP_AllocDosPacket();
    if (!dp)
        return FALSE;

    struct MsgPort *replyPort = &me->pr_MsgPort;

    dp->dp_Type = action;
    dp->dp_Arg1 = arg1;
    dp->dp_Arg2 = arg2;
    dp->dp_Arg3 = arg3;
    dp->dp_Arg4 = arg4;
    dp->dp_Arg5 = arg5;
    dp->dp_Arg6 = arg6;
    dp->dp_Arg7 = arg7;
    dp->dp_Res1 = 0;
    dp->dp_Res2 = 0;

    ASUP_SendPkt(dp, port, replyPort);

    dp = ASUP_WaitPkt(replyPort);

    LONG res = dp->dp_Res1;
    if (res2)
        *res2 = dp->dp_Res2;

    me->pr_Result2 = dp->dp_Res2;

    ASUP_FreePkt(dp);

    return res;
}

BOOL ASUP_NameFromLock(BPTR lock, STRPTR buffer, LONG length)
{
    if ((length <= 0) || !lock)
        return FALSE;

    struct FileInfoBlock *fib = (struct FileInfoBlock *) AllocMem(sizeof (struct FileInfoBlock), MEMF_CLEAR);
    if (!fib)
        return FALSE;

    BPTR mylock = DupLock(lock);
    if (!mylock)
    {
        FreeMem (fib, sizeof (struct FileInfoBlock));
        return FALSE;
    }

    // we start at the end (to avoid recursion) and word back to front

    char *name  = (char *) &buffer[length-1];
    *name = '\0';

	BPTR mylock2;
	BOOL err = FALSE;
    while ((mylock2 = ParentDir(mylock)))
    {
        if (Examine (mylock, fib))
        {
			//printf ("ASUP_NameFromLock: fib->fib_FileName=%s\n", fib->fib_FileName);
            LONG len = strlen ((char*) fib->fib_FileName);
            if ((STRPTR)(name-(len+4)) < buffer)
            {
                UnLock(mylock2);
				err = TRUE;
                goto clean_exit;
            }

            if (*name)
                *--name = '/';

            CopyMem (fib->fib_FileName, name-len, len);
            name -= len;
        }
		else
		{
			UnLock (mylock2);
			err = TRUE;
            goto clean_exit;
        }
		UnLock (mylock);

        mylock = mylock2;
    }

    if (IoErr())
	{
		err = TRUE;
        goto clean_exit;
	}

	// prepend device name -> extract from lock
    *--name = ':';

	struct FileLock *fl = BADDR(mylock);
	struct DeviceList *dl = BADDR(fl->fl_Volume);
	char *device_name = BADDR(dl->dl_Name);
    LONG len = *device_name++;
	// printf ("ASUP_NameFromLock: device_name=%s\n", device_name);
    // for (int i=0; i<6; i++)
    //     printf ("%c [%d]\n", device_name[i], device_name[i]);

    if ((STRPTR)(name-len) < buffer)
    {
		err = TRUE;
        goto clean_exit;
    }
    strncpy ((char *)buffer, device_name, len);

	// move to front
    strcpy ((char *) (buffer+len), name);

clean_exit:
	UnLock (mylock);
    FreeMem (fib, sizeof (struct FileInfoBlock));

	return !err;
}
