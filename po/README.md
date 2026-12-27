Translators
===========

Before starting translation of the words/texts, that we have in the program, the po files
needs to be updated
 - cd po            (Always be in the po folder)
 - ./updatepo.sh    (Updates po from source code and shows status)

Updating the catalog requires GNU gettext and Python 3. The script also
extracts display information from `deps/sysobj_early` and x86 CPU flag
descriptions from `data/cpuflags.json`. To regenerate only `hardinfo2.pot`
without updating the translations, run `./updatepo.sh --pot-only` or
build the CMake `pot` target.

When done the .po files are ready to be changed, thanx for helping with translation.


Status
------
This is an example of status of the different languages including your own after
editing - use the ./updatepo.sh


hardinfo2.pot now has 1537 strings (no change), with 74 c-format strings

- [x] da.po : (0 / 1537 remain untranslated, needs work/fuzzy: 0)
- [x] de.po : (0 / 1537 remain untranslated, needs work/fuzzy: 0)
- [x] es.po : (0 / 1537 remain untranslated, needs work/fuzzy: 0)
- [x] fr.po : (0 / 1537 remain untranslated, needs work/fuzzy: 0)
- [x] hu.po : (0 / 1537 remain untranslated, needs work/fuzzy: 0)
- [x] ka.po : (0 / 1537 remain untranslated, needs work/fuzzy: 0)
- [x] ko.po : (0 / 1537 remain untranslated, needs work/fuzzy: 0)
- [x] pt_BR.po : (0 / 1537 remain untranslated, needs work/fuzzy: 0)
- [x] pt.po : (0 / 1537 remain untranslated, needs work/fuzzy: 0)
- [x] ru.po : (0 / 1537 remain untranslated, needs work/fuzzy: 0)
- [x] sv.po : (0 / 1537 remain untranslated, needs work/fuzzy: 0)
- [x] tr.po : (0 / 1537 remain untranslated, needs work/fuzzy: 0)
- [x] uk_UA.po : (0 / 1537 remain untranslated, needs work/fuzzy: 0)
- [x] zh_CN.po : (0 / 1537 remain untranslated, needs work/fuzzy: 0)
- [x] zh_TW.po : (0 / 1537 remain untranslated, needs work/fuzzy: 0)

Needs work/fuzzy typically has to do with spaces/periods at begin/end of translation.


Editing
-------
Use the poedit program installed by:
 - apt install poedit  (Debian flavours)
 - yum install poedit  (Redhat flavours)

Start the program:
 - poedit ./xx.po   (xx=LANGUAGE-2LETTER-SMALL-CAPS)

NOTE: In poedit please only do translation and use find, validate and save.


New Language
------------
 - cp NEW xx.po  (xx=LANGUAGE-2LETTER-SMALL-CAPS)
 - emacs ./xx.po    (edit the empty po and change all CHANGE-* accordingly)
 - ./updatepo.sh    (updates the po with all the words/text we have in the program and shows status)
 - ready to edit - see above


Backup and Commit to GitHub
---------------------------
 - git add xx.po    (If you have made a new language translation)
 - git commit xx.po (Just commit your changed translation file to local repo)
 - git push         (Push it to github)

It is better to make a git push too much than loose all your great work.
Update gettext translation files.

