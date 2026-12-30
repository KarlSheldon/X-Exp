/* Clean-room public header for fifo.library v38.4 */
#ifndef LIBRARIES_FIFO_H
#define LIBRARIES_FIFO_H

#include <exec/types.h>
#include <exec/ports.h>

#define FIFONAME "fifo.library"

#define FIFOF_READ      0x00000100UL
#define FIFOF_WRITE     0x00000200UL
#define FIFOF_NORMAL    0x00000400UL
#define FIFOF_NBIO      0x00000800UL
#define FIFOF_KEEPIFD   0x00002000UL
#define FIFOF_EOF       0x00004000UL
#define FIFOF_RREQUIRED 0x00008000UL

#define FREQ_RPEND  1L
#define FREQ_WAVAIL 2L
#define FREQ_ABORT  3L

typedef void *FifoHan;

#ifdef __cplusplus
extern "C" {
#endif

FifoHan OpenFifo(char *name, LONG bytes, LONG flags);
VOID    CloseFifo(FifoHan fifo, LONG flags);
LONG    ReadFifo(FifoHan fifo, char **buf_out, LONG bytes);
LONG    WriteFifo(FifoHan fifo, char *buf, LONG bytes);
VOID    RequestFifo(FifoHan fifo, struct Message *msg, LONG req);
LONG    BufSizeFifo(FifoHan fifo);

#ifdef __cplusplus
}
#endif

#endif /* LIBRARIES_FIFO_H */
