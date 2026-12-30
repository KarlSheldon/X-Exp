# ARexx Specification Notes (from AmigaOS 3.1 ARexx Manual)

```text
COPYRIGHT
Copyright © 1993 by Commodore Electronics Limited. All rights Reserved. This document may not, in
wh oie or in part, be copied, photocopied , reproduced, translated or reduced to any electronic medium or
maehine readable form without prior eonse nt, in writing, from Commodore Eleetronies Limited.
If this produet is being aequired for on behalf of the United States of Ameriea , its ageneies andlor
instrumentalities, it is provided with RESTRICTED RIGHTS, and all use, duplieation, or diselosure with
respeetto the included software and doeumentation is subjeetto the restrietions set forth in subdivision
(b) (3) (ii) of The Rights in Teehnieal Data and Computer Software elause at 252.227-7013 of the DOD
FAR . Unless otherwise indieated, the manufaeturer/integrator is Commodore Business Machines, Ine.,
1200 Wilson Drive , West Chester, PA 19380.
The material set forth in the AmigaDOS User's Guide is adapted from The AmigaDOS Manual, 2nd
Edition , Copyright © 1987 by Commodore-Amig a, Ine. used by permission of Bantam Books. All Rights
Reserved. The Times Roman, Helvetiea Medium, and Courier fonts included in the Fonts directory on the
Fonts disk are Copyright © 1985, 1987 Adobe Systems, Ine. The CG Times, Univers Medium, and
LetterGothic fonts included on the Fonts disk are Copyright © 1990 by Agfa Corporation and under
lieense from the Agfa Corporation.


DISCLAIMER
With this doeument Commodore makes no warranties or representations, either expressed or implied ,
with respeet to the produets deseribed herein. The information presented herein is being supplied on an
"AS IS" basis and is exp ressly subject to change without notiee. The entire risk as to the use of this
information is assumed by the user. IN NO EVENT WILL COMMODORE BE LlABLE FOR DIRECT,
INDIRECT, INCIDENTAL, OR CONSEQUENTIAL DAMAGES RESULTING FROM ANY CLAIM
ARISING OUT OF THE INFORMATION PRESENTED HEREIN , EVEN IF IT HAS BEEN ADVISED OF
THE POSSIBILITIES OF SUCH DAMAGES. SOME STATES DO NOT ALLOW THE LIMITATION OF
IMPLIED WARRANTIES OR DAMAGES , SO THE ABOVE LlMITATIONS MAY NOT APPLY.


TRADEMARKS
Commodore, the Commodore logo, CBM, and AUTOCONFIG are trademarks of Commodore )':I eetronies
Limited in the Un ited States and other countries. Amiga , AmigaDOS, Kickstart, Workbeneh and
Bridgeboard are trademarks of Commodore-Amiga, Ine. in the United States and other countries.

MS-DOS is a registered trademark of Microsoft Corporation. Compugraphie, CG, and Intellifont are
registered trademarks of Agfa Corp. CG Triumvirate is a trademark of Afga Corp. CG Times is based on
Times New Roman under lieense from The Monotype·Corporation pie. Times New Roman is a registered
trademark of Monotype Corporation. Univers is a registered trademark of Linotype AG. Universe is under
lieense from Haas Typefoundry lId. Diabio is a registered trademark of Xerox Corporation ; Epson is a
registered trademark of Epson America, Ine.; IBM and Proprinter XL are registered trademarks of
International Business Maehines Corp; Imagewriter is a trademark of Apple Computer, Inc. ; Laserjet and
Laserj et PLUS are trademarks of Hewlell-Paekard Company; NEC and Pinwriter are registered
trademarks of NEC Information Systems; Okidata is a registered trademark of Okidata, a division of Oki
Ameriea , Ine.; Okimate 20 is a trademark of Okidata, a division of Oki Ameriea., Inc. This doeument may
also eontain referenees to other trademarks whieh are believed to belong to the sources assoeiated
therewith.

Coverdesign and Print by Village Tranic
Village Tranic Marketing GmbH, Wellweg 95, 31157 Sarstedt, Germany


This book was praduced using a variety of Commodore systems by Isabelle Veseyand
Robert Stephenson Weir.




P/N: 371085-01
Table of Contents


. Chapter 1
Introducing ARexx
Who is ARexx For? ..........................................•............................... 1-1
ARexx on the Amiga ........................................................................ 1-2
ARexx Features .................................. ;............................................. 1-3



Chapter2
Getting Started
Starting ARexx .................... ~ ............................................................ 2-1
     To Start ARexx Automatically ...... ... ...... .... .... ..... .... .... .... ............ ... ...... ... 2-1
     To Start ARexx Manually ....... ............ .... ....... ........ .......... ............. ......... ..2-2
About ARexx Programs ...................................................................2-2
     Running ARexx Programs ...... ....... .. ..... ........ ... .. .. ... .... .. .. ... .. ....... .... ... .. .. 2-3
Program Examples ..........................................................................2-4
      Amiga.rexx ...... ..... .... .. .:.. .. ....... .......... .:............. ............... ........... ... .. .. .. .. 2-5
    . Age.rexx ... ...... .... ........ ...... ....... ... .... ....... ..... ...... .... ....... ...... .... ........ ....... 2
```
