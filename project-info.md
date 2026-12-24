# Project Info

## index

+--------------+----------------------------------------------+
| alias        | symbol                                       |
+==============+==============================================+
| @char        | const char* const                            |
| @module-path | ${CMAKE_CURRENT_SOURCE_DIR}/../jam           |
| @source      | ${CMAKE_CURRENT_SOURCE_DIR}/Source           |
| @generated   | ${CMAKE_CURRENT_SOURCE_DIR}/Source/generated |
+--------------+----------------------------------------------+

## root

+------+--------------+--------------------+
| name | value        | description        |
+======+==============+====================+
| jam  | @module-path | JAM framework root |
+------+--------------+--------------------+

## project info

```
@brief Project metadata — the ProjectInfo namespace, generated.

Every field is a complete literal; nothing downstream derives, concatenates, or restates a value.
```

+------------------+-------+--------------------------------------------------+-----------+--------------------------------------------------+
| name             | type  | value                                            | format    | description                                      |
+==================+=======+==================================================+===========+==================================================+
| projectName      | @char | saw                                              | toLiteral | Safe Atomic Writer                               |
| companyName      | @char | JRENG                                            | toLiteral | Company name.                                    |
| legalCompanyName | @char | Jubilant Research of Eclectic Novelty Generation | toLiteral | Full legal company name.                         |
| versionString    | @char | 0.0.1                                            | toLiteral | Product version string.                          |
| versionNumber    | int   | 0x1                                              |           | Product version, hex encoding.                   |
| productWebsite   | @char | `https://jrengmusic.com`                         |           | Product website URL.                             |
| companyEmail     | @char | info@jrengmusic.com                              | toLiteral | Company contact email.                           |
| presetExtension  | @char | saw                                              | toLiteral | Preset file extension, without the leading dot.  |
| presetDefault    | @char | INIT                                             | toLiteral | Default init preset name, without the extension. |
+------------------+-------+--------------------------------------------------+-----------+--------------------------------------------------+

## cmake

+-----------------------------+----------------------------------------------------------------------+-------------------------------------+
| key                         | value                                                                | description                         |
+=============================+======================================================================+=====================================+
| projectDescription          | Safe Atomic Writer                                                   | Project description, single line    |
+-----------------------------+----------------------------------------------------------------------+-------------------------------------+
| minimumVersion              | 3.25                                                                 | CMake minimum version               |
+-----------------------------+----------------------------------------------------------------------+-------------------------------------+
| cxxStandard                 | 17                                                                   | C++ language standard               |
+-----------------------------+----------------------------------------------------------------------+-------------------------------------+
| deploymentTarget            | `11.0`                                                               | Minimum macOS deployment target     |
+-----------------------------+----------------------------------------------------------------------+-------------------------------------+
| architecture                | x86_64;arm64                                                         | macOS architectures                 |
+-----------------------------+----------------------------------------------------------------------+-------------------------------------+
| msvcRuntime                 | `MultiThreaded$<$<CONFIG:Debug>:Debug>`                              | MSVC runtime library selection      |
+-----------------------------+----------------------------------------------------------------------+-------------------------------------+
| modulePath                  | @module-path                                                         | User module root                    |
+-----------------------------+----------------------------------------------------------------------+-------------------------------------+
| installDirectory            | $<IF:$<PLATFORM_ID:Windows>,$ENV{USERPROFILE},$ENV{HOME}>/.local/bin | Installed binary directory          |
+-----------------------------+----------------------------------------------------------------------+-------------------------------------+
| bundleIdentifier            | com.jrengmusic.saw                                                   | Bundle identifier                   |
+-----------------------------+----------------------------------------------------------------------+-------------------------------------+
| targetName                  | saw                                                                  | CMake target name                   |
+-----------------------------+----------------------------------------------------------------------+-------------------------------------+
| companyCopyright            | © 2026 JRENG                                                         | Company copyright notice            |
+-----------------------------+----------------------------------------------------------------------+-------------------------------------+
| productName                 | saw                                                                  | Product name                        |
+-----------------------------+----------------------------------------------------------------------+-------------------------------------+
| buildVersion                | 0.0.1                                                                | Build version string                |
+-----------------------------+----------------------------------------------------------------------+-------------------------------------+
| documentExtensions          | saw                                                                  | Document file extensions            |
+-----------------------------+----------------------------------------------------------------------+-------------------------------------+
| interproceduralOptimization | ON                                                                   | CMAKE_INTERPROCEDURAL_OPTIMIZATION  |
+-----------------------------+----------------------------------------------------------------------+-------------------------------------+
| compileJobMemory            | 1280                                                                 | Compile pool RAM per job, MiB       |
+-----------------------------+----------------------------------------------------------------------+-------------------------------------+
| repository                  | jrengmusic/saw                                                       | GitHub repository of the release    |
+-----------------------------+----------------------------------------------------------------------+-------------------------------------+
| installerResourceDirectory  | ${CMAKE_SOURCE_DIR}/cast/installer/resources                         | Installer artwork directory         |
+-----------------------------+----------------------------------------------------------------------+-------------------------------------+
| installDirectoryWindows     | $PROFILE\\.local\\bin                                                | Windows installer default directory |
+-----------------------------+----------------------------------------------------------------------+-------------------------------------+

## modules

+--------------+----------------------------+------------------------------------------------------+-------------------------------------------------------------------------------------------------------+
| root         | name                       | dependencies                                         | description                                                                                           |
+==============+============================+======================================================+=======================================================================================================+
| @module-path | jam_core                   | Threads::Threads                                     | JAM Core                                                                                              |
| @module-path | jam_json_filter            | jam_core                                             | jq filter language: parse, validate and run a program over jam::JsonDocument trees                    |
| @module-path | jam_cryptography           | jam_core                                             | SHA-256 and cryptographic hashing utilities                                                           |
| @module-path | jam_events                 | jam_core                                             | Clean-room MessageManager, Timer, MessageUpdater, ChangeBroadcaster, and IPC                          |
| @module-path | jam_data_structures        | jam_core jam_events                                  | Properties tree, lock-free Parameters, and the Model over both                                        |
| @module-path | jam_git                    | jam_core                                             | Git index and object reader over jam::Document                                                        |
| @module-path | jam_syntax_tree            | jam_core                                             | Programming-language tokenizers and parsers over jam::Document                                        |
| @module-path | jam_terminal               | jam_core jam_events jam_data_structures              | VT read-side engine, TTY, protocol vocabulary, keyboard encoding                                      |
| @module-path | jam_model_context_protocol | jam_core jam_events jam_data_structures jam_terminal | Model Context Protocol over stdio: newline framing, JSON Schema 2020-12 validation, server and client |
+--------------+----------------------------+------------------------------------------------------+-------------------------------------------------------------------------------------------------------+

## help modules

+--------------+-----------------------+-----------------------------------------------------------------------------------------------------------+--------------------------------------------------------------------------------------------------+
| root         | name                  | dependencies                                                                                              | description                                                                                      |
+==============+=======================+===========================================================================================================+==================================================================================================+
| @module-path | jam_document          | jam_core                                                                                                  | Universal line break and reflow (UAX #14)                                                        |
| @module-path | jam_markdown          | jam_core jam_document jam_web                                                                             | Clean-room native CommonMark + GFM markdown parsing and rendering                                |
| @module-path | jam_graphics          | jam_core jam_data_structures jam_events jam_style                                                         | Graphics utilities, blur, shadows, colours, fonts, mesh                                          |
| @module-path | jam_web               | jam_core                                                                                                  | HTML authored-subset and CSS Syntax Level 3 subset tokenizers and parsers                        |
| @module-path | jam_style             | jam_core                                                                                                  | JAM Style — colour, font, icon and metric ids                                                    |
| @module-path | jam_gui_basics        | jam_core jam_events jam_graphics jam_data_structures jam_style jam_document                               | GUI foundation — Component, Window, widgets and style                                            |
| @module-path | jam_mermaid_diagram   | jam_core jam_document jam_web                                                                             | Clean-room native mermaid diagram parsing over jam::Document producing the semantic Element tree |
| @module-path | jam_markdown_graphics | jam_core jam_document jam_graphics jam_gui_basics jam_markdown jam_mermaid_diagram jam_style jam_terminal | Markdown and mermaid materialisation, layout and view component                                  |
| @module-path | jam_tui               | jam_core jam_events jam_graphics jam_style jam_markdown jam_markdown_graphics jam_gui_basics jam_terminal | Terminal user interface components, painted through the terminal graphics context                |
+--------------+-----------------------+-----------------------------------------------------------------------------------------------------------+--------------------------------------------------------------------------------------------------+

## source glob

+---------+-----------+-------------------------------------+
| path    | extension | description                         |
+=========+===========+=====================================+
| @source | cpp       | Source .cpp files                   |
| @source | h         | Source headers, including generated |
+---------+-----------+-------------------------------------+

## macro

+------------------+---------------------------------------------------+-------------------------------------------------+
| name             | value                                             | description                                     |
+==================+===================================================+=================================================+
| win32LeanAndMean | `$<$<PLATFORM_ID:Windows>:WIN32_LEAN_AND_MEAN=1>` | Exclude rarely used Windows headers             |
| nominmax         | `$<$<PLATFORM_ID:Windows>:NOMINMAX=1>`            | No Windows min/max macros                       |
| win32Ie          | `$<$<PLATFORM_ID:Windows>:_WIN32_IE=0x0A00>`      | Windows IE platform version                     |
| haveFreetype     | HAVE_FREETYPE                                     | FreeType font backend, consumed by jam_graphics |
| haveUnistdH      | `$<$<NOT:$<PLATFORM_ID:Windows>>:HAVE_UNISTD_H>`  | POSIX unistd.h present, non-Windows             |
| debugConfig      | `$<$<CONFIG:Debug>:DEBUG=1;_DEBUG=1>`             | Enable JAM_DEBUG in Debug builds                |
| releaseConfig    | `$<$<NOT:$<CONFIG:Debug>>:NDEBUG=1>`              | Disable assertions in Release builds            |
+------------------+---------------------------------------------------+-------------------------------------------------+

## include

+------------+--------------+-------------------------------------------+
| name       | value        | description                               |
+============+==============+===========================================+
| modulePath | @module-path | User module root, for #include resolution |
| generated  | @generated   | Generated headers                         |
+------------+--------------+-------------------------------------------+

## help

+-------------+-------------------------------+------------------------------------+
| name        | value                         | description                        |
+=============+===============================+====================================+
| help        | Source/HELP.md                | Help document source               |
| findHelp    | Source/help/find.md           | Find verb help document            |
| replaceHelp | Source/help/replace.md        | Replace verb help document         |
| linesHelp   | Source/help/lines.md          | Lines verb help document           |
| fieldsHelp  | Source/help/fields.md         | Fields verb help document          |
| patchHelp   | Source/help/patch.md          | Patch verb help document           |
| writeHelp   | Source/help/write.md          | Write verb help document           |
| pageHelp    | Source/help/page.md           | Page verb help document            |
| undoHelp    | Source/help/undo.md           | Undo verb help document            |
| excerptHelp | Source/help/excerpt.md        | Excerpt verb help document         |
| jsonHelp    | Source/help/json.md           | Json verb help document            |
| countHelp   | Source/help/count.md          | Count verb help document           |
| sortHelp    | Source/help/sort.md           | Sort verb help document            |
| diffHelp    | Source/help/diff.md           | Diff verb help document            |
| styleSheet  | ../jam/jam_tui/page/style.css | Stylesheet, embedded as BinaryData |
+-------------+-------------------------------+------------------------------------+

## binary

+-------+-------------------+---------------------------------------+
| name  | value             | description                           |
+=======+===================+=======================================+
| tools | Source/tools.json | MCP tool list, embedded as BinaryData |
+-------+-------------------+---------------------------------------+

## help binary

+------+--------------------+----------------------------------+
| name | value              | description                      |
+======+====================+==================================+
| help | ${CAST_HELP_FILES} | Help documents BinaryData inputs |
+------+--------------------+----------------------------------+

## app binary

+--------+-----------------------------------------------------------------+------------------------------------+
| name   | value                                                           | description                        |
+========+=================================================================+====================================+
| binary | ${CAST_FRAME_FILES} ${CAST_DOCUMENT_FILES} ${CAST_BINARY_FILES} | Application BinaryData input files |
+--------+-----------------------------------------------------------------+------------------------------------+

## library

+------+-------+-------------+
| name | value | description |
+======+=======+=============+
+------+-------+-------------+

## toolchain

+----------+---------+----------------------------------------------------------------------------+
| argument | command | flag                                                                       |
+==========+=========+============================================================================+
|          | cast    | ../jam/cast/spell.md                                                       |
+----------+---------+----------------------------------------------------------------------------+
|          | cmake   | -S . -B Builds/Release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCAST_SIGN=ON  |
+----------+---------+----------------------------------------------------------------------------+
|          | ninja   | -C Builds/Release                                                          |
+----------+---------+----------------------------------------------------------------------------+
|          | cmake   | -P gh.cmake                                                                |
+----------+---------+----------------------------------------------------------------------------+
| debug    | cast    | ../jam/cast/spell.md                                                       |
+----------+---------+----------------------------------------------------------------------------+
| debug    | cmake   | -S . -B Builds/Debug -G Ninja -DCMAKE_BUILD_TYPE=Debug                     |
+----------+---------+----------------------------------------------------------------------------+
| debug    | ninja   | -C Builds/Debug                                                            |
+----------+---------+----------------------------------------------------------------------------+
| no-sign  | cast    | ../jam/cast/spell.md                                                       |
+----------+---------+----------------------------------------------------------------------------+
| no-sign  | cmake   | -S . -B Builds/Release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCAST_SIGN=OFF |
+----------+---------+----------------------------------------------------------------------------+
| no-sign  | ninja   | -C Builds/Release                                                          |
+----------+---------+----------------------------------------------------------------------------+

## pack

+----------+------------+------------+-----------------------------------+
| name     | mac        | win        | description                       |
+==========+============+============+===================================+
| folder   | ../Release | ../Release | Archive folder                    |
| format   | pkg        | exe        | Archive format                    |
| platform | macOS      | Windows    | Platform word in the archive name |
+----------+------------+------------+-----------------------------------+

## release notes

+----------------------------------------------------------------------------------------------------------------------+
| note                                                                                                                 |
+======================================================================================================================+
| First release: SAW replaces sed, grep, and file-oriented awk with one deterministic, dry-run-first, atomic CLI tool. |
+----------------------------------------------------------------------------------------------------------------------+

## release

+-------------------------+--------------------------------+-------------------+--------------------------------+--------+--------------------------------------------------+
| name                    | mac                            | win               | clangCl                        | stage  | description                                      |
+=========================+================================+===================+================================+========+==================================================+
| shadow                  | -Wno-shadow                    | /wd4456           | -Wno-shadow                    |        | Lambda captures / declarations may shadow        |
|                         |                                |                   |                                |        | intentionally                                    |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+--------------------------------------------------+
| unusedParameter         | -Wno-unused-parameter          | /wd4100           | -Wno-unused-parameter          |        | Debug/template code may not use all parameters   |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+--------------------------------------------------+
| floatEqual              | -Wno-float-equal               |                   | -Wno-float-equal               |        | Exact floating-point comparisons                 |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+--------------------------------------------------+
| signConversion          | -Wno-sign-conversion           |                   | -Wno-sign-conversion           |        | Array indexing, safe in this context             |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+--------------------------------------------------+
| switchEnum              | -Wno-switch-enum               |                   | -Wno-switch-enum               |        | Not every enum switch handles every enumerator   |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+--------------------------------------------------+
| floatToDoubleConversion | -Wno-implicit-float-conversion | /wd4244           | -Wno-implicit-float-conversion |        | Conversions between float and double             |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+--------------------------------------------------+
| macroRedefined          | -Wno-macro-redefined           | /wd4005           | -Wno-macro-redefined           |        | Macro redefinition                               |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+--------------------------------------------------+
| permissiveMinus         |                                | /permissive-      |                                |        | Standards conformance matching clang —           |
|                         |                                |                   |                                |        | Function::Map identity-cast deduction needs it   |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+--------------------------------------------------+
| rvalueCast              |                                | /Zc:rvalueCast    |                                |        | Off by default, not implied by /permissive- —    |
|                         |                                |                   |                                |        | needed for correct T deduction                   |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+--------------------------------------------------+
| warningLevel4           |                                | /W4               |                                |        | Warning level 4                                  |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+--------------------------------------------------+
| fullPathInPdb           |                                | /FC               |                                |        | Full path in PDB, required for debugger          |
|                         |                                |                   |                                |        | source-line resolution                           |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+--------------------------------------------------+
| optimization            | -O3                            | /O2               | /clang:-O3                     |        | Full optimization                                |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+--------------------------------------------------+
| linkTimeOptimization    | -flto                          | /GL               | -flto                          |        | Link-time optimization codegen                   |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+--------------------------------------------------+
| linkTimeCodegen         |                                | /LTCG             |                                | linker | MSVC whole-program link-time codegen             |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+--------------------------------------------------+
| deadCodeStripping       | -dead_strip                    | /OPT:REF          |                                | linker | Strip unreferenced functions and data            |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+--------------------------------------------------+
| deadDylibStripping      | -Wl,-dead_strip_dylibs         |                   |                                | linker | Drop the libraries that no live code references. |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+--------------------------------------------------+
| exportedSymbols         | -Wl,-exported_symbol,_main     |                   |                                | linker | Export the entry point only.                     |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+--------------------------------------------------+
| identicalCodeFolding    |                                | /OPT:ICF          |                                | linker | Fold identical COMDATs                           |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+--------------------------------------------------+
| mainThreadStackSize     | -Wl,-stack_size,0x10000000     | /STACK:0x10000000 |                                | linker | Main thread stack for deep jq recursion          |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+--------------------------------------------------+

## debug

+-------------------------+--------------------------------+-------------------+--------------------------------+--------+------------------------------------------------+
| name                    | mac                            | win               | clangCl                        | stage  | description                                    |
+=========================+================================+===================+================================+========+================================================+
| shadow                  | -Wno-shadow                    | /wd4456           | -Wno-shadow                    |        | Lambda captures / declarations may shadow      |
|                         |                                |                   |                                |        | intentionally                                  |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+------------------------------------------------+
| unusedParameter         | -Wno-unused-parameter          | /wd4100           | -Wno-unused-parameter          |        | Debug/template code may not use all parameters |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+------------------------------------------------+
| floatEqual              | -Wno-float-equal               |                   | -Wno-float-equal               |        | Exact floating-point comparisons               |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+------------------------------------------------+
| signConversion          | -Wno-sign-conversion           |                   | -Wno-sign-conversion           |        | Array indexing, safe in this context           |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+------------------------------------------------+
| switchEnum              | -Wno-switch-enum               |                   | -Wno-switch-enum               |        | Not every enum switch handles every enumerator |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+------------------------------------------------+
| floatToDoubleConversion | -Wno-implicit-float-conversion | /wd4244           | -Wno-implicit-float-conversion |        | Conversions between float and double           |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+------------------------------------------------+
| macroRedefined          | -Wno-macro-redefined           | /wd4005           | -Wno-macro-redefined           |        | Macro redefinition                             |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+------------------------------------------------+
| permissiveMinus         |                                | /permissive-      |                                |        | Standards conformance matching clang —         |
|                         |                                |                   |                                |        | Function::Map identity-cast deduction needs it |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+------------------------------------------------+
| rvalueCast              |                                | /Zc:rvalueCast    |                                |        | Off by default, not implied by /permissive- —  |
|                         |                                |                   |                                |        | needed for correct T deduction                 |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+------------------------------------------------+
| warningLevel4           |                                | /W4               |                                |        | Warning level 4                                |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+------------------------------------------------+
| fullPathInPdb           |                                | /FC               |                                |        | Full path in PDB, required for debugger        |
|                         |                                |                   |                                |        | source-line resolution                         |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+------------------------------------------------+
| optimization            | -O0                            | /Od               |                                |        | No optimization                                |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+------------------------------------------------+
| debugSymbols            | -g                             | /Zi               | /Z7                            |        | Debug symbols                                  |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+------------------------------------------------+
| mainThreadStackSize     | -Wl,-stack_size,0x10000000     | /STACK:0x10000000 |                                | linker | Main thread stack for deep jq recursion        |
+-------------------------+--------------------------------+-------------------+--------------------------------+--------+------------------------------------------------+
