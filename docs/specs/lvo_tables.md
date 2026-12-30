# Kickstart 3.1 Library/Device/Resource Index (from RKR Includes & Autodocs 3rd Ed)

- `amiga.library`
- `asl.library`
- `audio.device`
- `battclock.resource`
- `battmem.resource`
- `cia.resource`
- `clipboard.device`
- `commodities.library`
- `console.device`
- `disk.resource`
- `diskfont.library`
- `dos.library`
- `exec.library`
- `expansion.library`
- `gadtools.library`
- `gameport.device`
- `graphics.library`
- `icon.library`
- `iffparse.library`
- `input.device`
- `intuition.library`
- `keyboard.device`
- `keymap.library`
- `layers.library`
- `mathieeedoubtrans.library`
- `mathieeesingbas.library`
- `mathieeesingtrans.library`
- `mathtrans.library`
- `misc.resource`
- `narrator.device`
- `parallel.device`
- `potgo.resource`
- `printer.device`
- `rexxsyslib.library`
- `serial.device`
- `timer.device`
- `trackdisk.device`
- `translator.library`
- `utility.library`
- `workbench.library`

## Raw TOC Excerpt

```text
AMIGA ROM Kernel
 Reference Manual




T   H   I   R   DD   E   D   I   TF   |   O   N
AMIGA
ROM Kernel Reference Manual:
   Includes and Autodocs
                     Third Edition




   Commodore-Amiga, Incorporated




           AMIGA TECHNICAL REFERENCE SERIES

                              A
                             vv
            Addison-Wesley Publishing Company, Inc.

    Reading, Massachusetts Menlo Park, California New York
   Don Mills, Ontario Wokingham, England Amsterdam Bonn
         Sydney    Singapore Tokyo Madrid San Juan
           Paris   Seoul Milan Mexico City Taipei
Contributors:
Steve Beats, Dave Berezowski, Ray Brand, Robert Burns, Peter Cherna, Eric Cotton, Sam Dicker, Andy Finkel, Darren Greenwald,
William Hawes, Larry Hildebrand, Randell Jesup, Neil Katin, Kevin Klop, Bill Koester, Dale Larson, Dale Luck, Jim Mackraz,
R.J. Mical, Bryce Nesbitt, Bob Pariseau, Rob Peck, Tom Pohorsky, Carl Sassenrath, Carolyn Scheppner, Spencer Shanson,
Stan Shepard, Mike Sinz, and Bart Whitebook.



Book production and editing:
Dan Baker



Cover designer:
Hannus Design Associates



C language cross reference:
John Toebes and Doug Walker with SAS C Development System 5.10




Copyright © 1991 by Commodore Electronics Limited.

Many of the designations used by manufacturers and sellers to distinguish their products are claimed as trademarks. Where those designations appear in this book and
Addison-Wesley was aware of a trademark claim, the designations have been printed in initial caps. Amiga, Amiga 500, Amiga 1000, Amiga 2000, and Amiga 3000 are registered
trademark of Commodore-Amiga, Inc. AmigaDOS, Workbench, and Kickstart are trademarks of Commodore-Amiga, Inc. AUTOCONFIG is a trademark of Commodore Elec-
tronics Limited. 68000, 68010, 68020, 68030, 68040, and Motorola are trademarks of Motorola, Inc. ARexx is a trademark of Wishful Thinking Development Corp. Commodore
and the Commodore logo are registered trademarks of Commodore Electronics Limited. ADAPTAI]phacom is a registered trademark and Alphapro is trademark of Alphacom,
Inc. Aztec C and Manx are trademarks of Manx Software Systems. Brother is a registered trademark of Brother Industries, Ltd. Canon is a registered trademark of Canon USA,
Inc. CAPE and Inovatronics are trademarks of Inovatronics, Inc. Centronics is a registered trademark of Centronics Data Computer Corp. ColorMaster is a trademark of Cal-
Comp. Diablo is a registered trademark of Xerox Corporation. Epson is registered trademark of Epson America, Inc. Hisoft and Devpac Amiga are trademarks of HiSoft. IBM
is a registered trademark and Proprinter is a trademark of International Business Machines Corp. Imagewriter and Apple II are trademarks of Apple Computer, Inc. LaserJet
and PaintJet are trademarks of the Hewlett Packard Company. Lattice is a registered trademark of Lattice, Inc. LetterPro 20 is a trademark of Qume Corporation. NEC is a regis-
tered trademark of NEC Information Systems. Okidata is a registered trademark of Okidata, a division of Oki America, Inc. Okimate 20 is a trademark of Okidata, a division of
Oki America, Inc. Pinwriter is a registered trademark of NEC Information Systems. UNIX is a registered trademark of AT&T.



All rights reserved. No part of this publication may be reproduced, stored in a retrieval system, or transmitted, in any form or by any means, electronic, mechanical, photocopy-
ing, recording, or otherwise, without the prior written permission of the publisher. Printed in the United States of America. Published simultaneously in Canada.



Commodore item number: 327271-07


1234567
   89 10 AL 9594939291
First printing, May 1991
ISBN 0-201-56773-3




WARNING: The information described in this manual may contain errors or bugs, and may not function as described. All information is subject to enhancement or upgrade for
any reason including to fix bugs, add features, or change performance. As with all software upgrades, full compatibility, although a goal, cannot be guaranteed, and is in fact
unlikely.

DISCLAIMER: COMMODORE-AMIGA, INC., (‘COMMODORE") MAKES NO WARRANTIES, EITHER EXPRESSED OR IMPLIED, OR REPESENTATIONS WITH RESPECT
TO THE INFORMATION DESCRIBED HEREIN. SUCH INFORMATION IS PROVIDED ON AN "AS IS" BASIS AND IS EXPRESSLY SUBJECT TO CHANGE WITHOUT
NOTICE. IN NO EVENT WILL COMMODORE BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, OR CONSEQUENTIAL DAMAGES RESULTING FROM ANY
CLAIM ARISING OUT OF THE INFORMATION PRESENTED HEREIN, EVEN IF IT HAS BEEN ADVISED OF THE POSSIBILITY OF SUCH DAMAGES. SOME STATES DO
NOT ALLOW THE EXCLUSION OR LIMITATION OF IMPLIED WARRANTIES OR LIABILITIES FOR INCIDENTAL OR CONSEQUENTIAL DAMAGES, SO THE ABOVE
LIMITATION OR EXCLUSION MAY NOT APPLY.
                      CONTENTS
PIMPFOCMUCHION neces ceeccccessssssssesesesseeenssseeensseseennssesniseeesnsseseesnuseseeesessseese
LIDFOTY AUTOOCS ooo                           ca sessesssesnssesunseesuseeennsseensseeennssesnet
                 asl.library 
```
