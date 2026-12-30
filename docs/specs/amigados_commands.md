# AmigaDOS 3.1 Reference Checklists (extracted from AmigaDOS Quick Reference)

## Detected Command Headings

- `A2000`
- `Abacus`
- `About`
- `AflNGE`
- `Alias`
- `Amiga`
- `AmigaDOS`
- `Assign`
- `Avail`
- `BREflK`
- `CD`
- `Commands`
- `Copy`
- `DEL`
- `DPFormat`
- `DRTE`
- `Df2`
- `ED`
- `EHECUTE`
- `General`
- `ISBN`
- `Introduction`
- `LIST`
- `Prompt`
- `Reference`
- `System`
- `The`
- `Type`
- `Utilities`

## Raw Excerpt (first 6000 chars)

```text
HSSIGN^f"= RDDBUFFERSIP
BREflK        ]        BINDDRIUES
                       DRTE
CDPV
*-"■ ¥        /
              AflNGE   DIR
DISKCK/r^              DISKDOCTOR
                       ED
                       ELSE
     EndCLI       \ \FILENOTE
     EHECUTE
     FflULT            MRKED1R




Abacus                           ft#*
AmigaDOS
   Quick
Reference



 Hannes RQgheimer
  Christian Spanik




  Abacus!
    A Data Becker Book
First Printing, December 1988
Printed in U.SA.
Copyright © 1987,1988        Data Becker GmbH
                             MerowingerstraBe30

Copyright © 1988             Abacus
                             5370 52nd Street
                             Grand Rapids, MI 49508

This book is copyrighted. No part of this book may be
reproduced, stored in a retrieval system, or transmitted in any
form or by any means, electronic, mechanical, photocopying,
recording or otherwise, without the prior written pennission of
Abacus Software or Data Becker GmbH.

Every effort has been made to ensure complete and accurate
information concerning the material presented in this book.
However, Abacus Software can neither guarantee, nor be held
legally responsible for, any mistakes in printing or faulty
instructions contained in this book. The authors always
appreciate receiving notice of any errors or misprints.

Amiga 500, Amiga 1000, Amiga 2000, AmigaDOS and Amiga
are trademarks or registered trademarks of Commodore-Amiga,
Inc.

ISBN    1-55755-049-2

                                ii
Table   of   Contents




•   Introduction              1

•   About this Guide         2

•   General Information       5

•   Commands                 10

•   Error Messages           90

•   CLI Shortcuts            94

    ASCH Table              96

•   Escape Sequences         98

•   Memory Map              101

•   Guru Meditation Codes   102

•   Quick Index             106

•   Subject Index           108

•   Index                   111




                   iii
Introduction




The AmigaDOS Quick Reference is for the intermediate
and advanced level AmigaDOS user. However, it is not an
introductory guide to AmigaDOS. We assume that you have a
general knowledge of the Amiga and experience in working with
AmigaDOS.

AmigaDOS is an exceptionally powerful disk operating system

users may be content to perform disk maintenance chores from
the Workbench, AmigaDOS is much more flexible than those
commands available torn the Workbench.

AmigaDOS features a large command set These commands are
difficult for most users to memorize, though. The AmigaDOS
Quick Reference lets you find AmigaDOS commands
quickly and easily.
About            this       Guide




This guide has three major sections: Introduction, General Infor
mation, Commands and three Indexes.

The Commands section describes all AmigaDOS commands in
alphabetical order followed by their syntax and description.

There are three indexes included in this guide for easy reference.
For example, if you know the name of the command, but are
unsure of its usage and syntax, refer to the Quick Index. Each
command is listed in alphabetical order, and refers you to the
page on which it can be found:

If you are looking for a command to perform a certain task and
you are not sure of its name or syntax, refer to the Subject
Index. There you will find each command in alphabetical order
according to task, with a brief description and the page on which
it can be found

For general information refer to the General Index.

The characters in the command descriptions need some
explanation. The following is a sample command:

DELETE Name    I Name2    ...   NamelO]   [ALL]   [QUIETIQ]


Command words are displayed in courier type like this:
Delete.

Values, names, etc. are written in uppercase and lowercase
letters. Name and Name2 are names, in this case filenames, that
can be entered after the command.
Abacus                                          About this Guide


The brackets [] are optional and need not be entered* They can
be used to handle additional possibilities and to make it easier to
iead

The character | stands for "or9'. In the above example the word
QUIET or (he letter Q can be entered.

... stands for further parameters. For example, with Delete
you can enter up to 10 different names here.
General                Information




Disk drive labels, devices (logical devices), etc.

DFO:, DF1: Disk drives (DF stands for "drive floppy").
DF2:, DF3: The four drives that AmigaDOS can access have
              numbers 0 through 3.
DHO:,         Partitions on any Amiga ready hard disk (over the
DH1:,...:     SCSI controller).
JHO:,         Amiga partitions on a PC ready hard disk.
JH1:, ...:
RAM:          RAM disk of the Amiga. Contains only enough
              memory needed for the contents.
PRT:          Addresses the printer set in Preferences.
              Command characters (see appendix "Standard
              printer command characters") are converted by the
              printer driver.
PAR:          Parallel interface. Used mostly for the printer. No
              command character conversion is done.
SER:          Serial interface with the parameters set in
              Preferences. No command character conver
              sion is done when a printer is connected with this
              interface.
CON:          Console device. Mostly an input/output window
              for AmigaDOS. After CON: the following window
              data can be entered:

MCON:X-startposition/Y-startposition/Width/Height/ [Window-Name]"


The descriptions for positions, width and height are pixels.
<Ctrl><\> closes a Con: window.

RAW:          Can open a window like a Con: device:
Abacus                                        General Information


"RfiW:X-startposition/y-startposition/Width/Height/ [Window-Name]"


Input in RAW: is passed on to AmigaDOS. The window can no
longer be closed because the <Ctrl><\> code does not work.

NIL
```
