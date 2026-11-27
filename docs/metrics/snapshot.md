# Generated Metrics

Base ref: `final`. Target ref: `HEAD`.

The script measures production `.cc` and `.hh` files from Git archives.
Tests, build output, dependencies, Markdown and the Python generator are
excluded. `assembly` is `Plugin/` plus the CLI composition root; `plugin`
is `Plugins/`; `core` is the remaining C++ host modules.

## Line inventory

| category | base files | base lines | target files | target lines | file delta | line delta |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| core | 72 | 9814 | 157 | 16685 | +85 | +6871 |
| assembly | 1 | 136 | 10 | 1629 | +9 | +1493 |
| plugin | 0 | 0 | 33 | 3580 | +33 | +3580 |

## Function complexity

| metric | base | target | delta |
| --- | ---: | ---: | ---: |
| functions | 359 | 1037 | +678 |
| total cyclomatic | 1273 | 1910 | +637 |
| maximum cyclomatic | 31 | 3 | -28 |
| maximum function lines | 86 | 70 | -16 |
| threshold violations | 106 | 0 | -106 |

## Target file inventory

| file | category | lines | responsibility |
| --- | --- | ---: | --- |
| `Editor/include/Editor.hh` | core | 206 | staged tree edits and typed field writes |
| `Editor/src/Create.cc` | core | 290 | staged tree edits and typed field writes |
| `Editor/src/Editor.cc` | core | 235 | staged tree edits and typed field writes |
| `Editor/src/EditorRead.cc` | core | 98 | staged tree edits and typed field writes |
| `Editor/src/Geometry.cc` | core | 290 | staged tree edits and typed field writes |
| `Editor/src/Geometry.hh` | core | 23 | staged tree edits and typed field writes |
| `Editor/src/History.cc` | core | 52 | staged tree edits and typed field writes |
| `Editor/src/Naming.cc` | core | 41 | staged tree edits and typed field writes |
| `Editor/src/Naming.hh` | core | 11 | staged tree edits and typed field writes |
| `Editor/src/Payload.cc` | core | 363 | staged tree edits and typed field writes |
| `Editor/src/Set.cc` | core | 38 | staged tree edits and typed field writes |
| `Editor/src/SetFields.hh` | core | 305 | staged tree edits and typed field writes |
| `Editor/src/SetLengthGeometryFields.hh` | core | 158 | staged tree edits and typed field writes |
| `Editor/src/SetLengthTextFields.hh` | core | 88 | staged tree edits and typed field writes |
| `Editor/src/SetShared.cc` | core | 74 | staged tree edits and typed field writes |
| `Editor/src/SetShared.hh` | core | 3 | staged tree edits and typed field writes |
| `Editor/src/SetSupport.hh` | core | 35 | staged tree edits and typed field writes |
| `Editor/src/SetTextContent.cc` | core | 85 | staged tree edits and typed field writes |
| `Editor/src/SetTranslation.hh` | core | 14 | staged tree edits and typed field writes |
| `Editor/src/SetValueFields.hh` | core | 136 | staged tree edits and typed field writes |
| `Editor/src/Structure.cc` | core | 247 | staged tree edits and typed field writes |
| `Editor/src/Translations.hh` | core | 24 | staged tree edits and typed field writes |
| `FileSystem/include/FileSystem.hh` | core | 70 | SVG/XML syntax, paths and directory adapter |
| `FileSystem/src/DirectoryReader.hh` | core | 19 | SVG/XML syntax, paths and directory adapter |
| `FileSystem/src/FileSystem.cc` | core | 249 | SVG/XML syntax, paths and directory adapter |
| `FileSystem/src/ParsedSvg.hh` | core | 22 | SVG/XML syntax, paths and directory adapter |
| `FileSystem/src/SvgAttributeReader.cc` | core | 139 | SVG/XML syntax, paths and directory adapter |
| `FileSystem/src/SvgDocument.cc` | core | 40 | SVG/XML syntax, paths and directory adapter |
| `FileSystem/src/SvgDocument.hh` | core | 55 | SVG/XML syntax, paths and directory adapter |
| `FileSystem/src/SvgDocumentWriter.cc` | core | 183 | SVG/XML syntax, paths and directory adapter |
| `FileSystem/src/SvgFields.hh` | core | 179 | SVG/XML syntax, paths and directory adapter |
| `FileSystem/src/SvgPayloadReaders.cc` | core | 124 | SVG/XML syntax, paths and directory adapter |
| `FileSystem/src/SvgReader.cc` | core | 269 | SVG/XML syntax, paths and directory adapter |
| `FileSystem/src/SvgReader.hh` | core | 13 | SVG/XML syntax, paths and directory adapter |
| `FileSystem/src/SvgReaderInternal.hh` | core | 166 | SVG/XML syntax, paths and directory adapter |
| `FileSystem/src/SvgSchema.cc` | core | 145 | SVG/XML syntax, paths and directory adapter |
| `FileSystem/src/SvgSchema.hh` | core | 25 | SVG/XML syntax, paths and directory adapter |
| `FileSystem/src/SvgValueReader.cc` | core | 39 | SVG/XML syntax, paths and directory adapter |
| `FileSystem/src/SvgValueReader.hh` | core | 24 | SVG/XML syntax, paths and directory adapter |
| `FileSystem/src/SvgWriter.cc` | core | 235 | SVG/XML syntax, paths and directory adapter |
| `FileSystem/src/SvgWriter.hh` | core | 9 | SVG/XML syntax, paths and directory adapter |
| `FileSystem/src/TinyXml2Adapter.cc` | core | 136 | SVG/XML syntax, paths and directory adapter |
| `FileSystem/src/TinyXml2Adapter.hh` | core | 9 | SVG/XML syntax, paths and directory adapter |
| `FileSystem/src/XmlSnapshot.cc` | core | 18 | SVG/XML syntax, paths and directory adapter |
| `FileSystem/src/XmlSnapshot.hh` | core | 56 | SVG/XML syntax, paths and directory adapter |
| `Interpreter/include/IntentServices.hh` | core | 111 | commands, projection and IR-to-Intent translation |
| `Interpreter/include/Interpreter.hh` | core | 296 | commands, projection and IR-to-Intent translation |
| `Interpreter/include/InterpreterApi.hh` | core | 284 | commands, projection and IR-to-Intent translation |
| `Interpreter/src/Commands.cc` | core | 136 | commands, projection and IR-to-Intent translation |
| `Interpreter/src/InterpreterDispatch.cc` | core | 136 | commands, projection and IR-to-Intent translation |
| `Interpreter/src/InterpreterHelpers.hh` | core | 175 | commands, projection and IR-to-Intent translation |
| `Interpreter/src/InterpreterProjection.cc` | core | 175 | commands, projection and IR-to-Intent translation |
| `Interpreter/src/InterpreterProjectionViews.cc` | core | 280 | commands, projection and IR-to-Intent translation |
| `Interpreter/src/InterpreterProperties.cc` | core | 136 | commands, projection and IR-to-Intent translation |
| `Interpreter/src/InterpreterRawProjection.cc` | core | 30 | commands, projection and IR-to-Intent translation |
| `Interpreter/src/InterpreterRegistration.cc` | core | 220 | commands, projection and IR-to-Intent translation |
| `Interpreter/src/InterpreterResults.cc` | core | 106 | commands, projection and IR-to-Intent translation |
| `Interpreter/src/InterpreterSessions.cc` | core | 62 | commands, projection and IR-to-Intent translation |
| `Interpreter/src/InterpreterTyped.cc` | core | 242 | commands, projection and IR-to-Intent translation |
| `Interpreter/src/OperationExecution.hh` | core | 155 | commands, projection and IR-to-Intent translation |
| `Interpreter/src/Presentation.hh` | core | 27 | commands, projection and IR-to-Intent translation |
| `Interpreter/src/PresentationEvent.cc` | core | 112 | commands, projection and IR-to-Intent translation |
| `Interpreter/src/PresentationEventText.cc` | core | 266 | commands, projection and IR-to-Intent translation |
| `Interpreter/src/PresentationRefusal.cc` | core | 70 | commands, projection and IR-to-Intent translation |
| `Interpreter/src/PresentationRefusalText.cc` | core | 267 | commands, projection and IR-to-Intent translation |
| `Interpreter/src/Visitor.hh` | core | 15 | commands, projection and IR-to-Intent translation |
| `Ir/include/Brief.hh` | core | 23 | closed frontend operations, data, flows and results |
| `Ir/include/Ir.hh` | core | 234 | closed frontend operations, data, flows and results |
| `Ir/include/IrValidation.hh` | core | 173 | closed frontend operations, data, flows and results |
| `Ir/include/Operation.hh` | core | 177 | closed frontend operations, data, flows and results |
| `Ir/include/OperationEdits.hh` | core | 152 | closed frontend operations, data, flows and results |
| `Ir/include/OperationValues.hh` | core | 21 | closed frontend operations, data, flows and results |
| `Ir/include/Read.hh` | core | 14 | closed frontend operations, data, flows and results |
| `Ir/src/Brief.cc` | core | 332 | closed frontend operations, data, flows and results |
| `Ir/src/OperationValues.cc` | core | 35 | closed frontend operations, data, flows and results |
| `Ir/src/Read.cc` | core | 137 | closed frontend operations, data, flows and results |
| `Model/include/Attr.hh` | core | 34 | SVG tree, history, storage and model values |
| `Model/include/BasicType.hh` | core | 184 | SVG tree, history, storage and model values |
| `Model/include/Color.hh` | core | 78 | SVG tree, history, storage and model values |
| `Model/include/Document.hh` | core | 246 | SVG tree, history, storage and model values |
| `Model/include/ElementName.hh` | core | 54 | SVG tree, history, storage and model values |
| `Model/include/Exhaustive.hh` | core | 6 | SVG tree, history, storage and model values |
| `Model/include/History.hh` | core | 43 | SVG tree, history, storage and model values |
| `Model/include/StagedTree.hh` | core | 19 | SVG tree, history, storage and model values |
| `Model/include/SvgId.hh` | core | 75 | SVG tree, history, storage and model values |
| `Model/include/SVGNode.hh` | core | 183 | SVG tree, history, storage and model values |
| `Model/include/TextValue.hh` | core | 63 | SVG tree, history, storage and model values |
| `Model/include/Transform.hh` | core | 382 | SVG tree, history, storage and model values |
| `Model/include/TreeStore.hh` | core | 251 | SVG tree, history, storage and model values |
| `Model/include/Units.hh` | core | 27 | SVG tree, history, storage and model values |
| `Model/include/ValueParser.hh` | core | 23 | SVG tree, history, storage and model values |
| `Model/src/Color.cc` | core | 124 | SVG tree, history, storage and model values |
| `Model/src/Document.cc` | core | 271 | SVG tree, history, storage and model values |
| `Model/src/History.cc` | core | 23 | SVG tree, history, storage and model values |
| `Model/src/TreeStore.cc` | core | 194 | SVG tree, history, storage and model values |
| `Model/src/TreeStoreEdit.cc` | core | 236 | SVG tree, history, storage and model values |
| `Model/src/TreeStoreHistory.cc` | core | 221 | SVG tree, history, storage and model values |
| `Model/src/TreeStoreRead.cc` | core | 173 | SVG tree, history, storage and model values |
| `Model/src/TreeStoreSupport.cc` | core | 99 | SVG tree, history, storage and model values |
| `Model/src/TreeStoreSupport.hh` | core | 28 | SVG tree, history, storage and model values |
| `Model/src/Units.cc` | core | 103 | SVG tree, history, storage and model values |
| `Model/src/ValueParserCore.cc` | core | 249 | SVG tree, history, storage and model values |
| `Model/src/ValueParserSupport.cc` | core | 180 | SVG tree, history, storage and model values |
| `Model/src/ValueParserSupport.hh` | core | 39 | SVG tree, history, storage and model values |
| `Model/src/ValueParserTransform.cc` | core | 194 | SVG tree, history, storage and model values |
| `Planner/include/Planner.hh` | core | 126 | backend intent routing and display state |
| `Planner/src/Planner.cc` | core | 201 | backend intent routing and display state |
| `Plugin/include/Plugin.hh` | assembly | 154 | plugin ABI, discovery, manifests, configuration and publication |
| `Plugin/include/PluginRuntime.hh` | assembly | 70 | plugin ABI, discovery, manifests, configuration and publication |
| `Plugin/src/PluginConfig.cc` | assembly | 322 | plugin ABI, discovery, manifests, configuration and publication |
| `Plugin/src/PluginConfig.hh` | assembly | 18 | plugin ABI, discovery, manifests, configuration and publication |
| `Plugin/src/PluginRegistration.cc` | assembly | 300 | plugin ABI, discovery, manifests, configuration and publication |
| `Plugin/src/PluginRuntimeLoad.cc` | assembly | 254 | plugin ABI, discovery, manifests, configuration and publication |
| `Plugin/src/Runtime.cc` | assembly | 135 | plugin ABI, discovery, manifests, configuration and publication |
| `Plugins/Basic/Basic.cc` | plugin | 139 | ordinary SVG shape descriptors, creates and handlers |
| `Plugins/Basic/BasicCommon.cc` | plugin | 61 | ordinary SVG shape descriptors, creates and handlers |
| `Plugins/Basic/BasicCommon.hh` | plugin | 20 | ordinary SVG shape descriptors, creates and handlers |
| `Plugins/Basic/BasicCreate.cc` | plugin | 305 | ordinary SVG shape descriptors, creates and handlers |
| `Plugins/Basic/BasicCreate.hh` | plugin | 22 | ordinary SVG shape descriptors, creates and handlers |
| `Plugins/Basic/BasicCreateCommands.cc` | plugin | 50 | ordinary SVG shape descriptors, creates and handlers |
| `Plugins/Basic/BasicCreateIntents.cc` | plugin | 94 | ordinary SVG shape descriptors, creates and handlers |
| `Plugins/Basic/BasicCreateIntents.hh` | plugin | 32 | ordinary SVG shape descriptors, creates and handlers |
| `Plugins/Basic/BasicCreateSupport.hh` | plugin | 15 | ordinary SVG shape descriptors, creates and handlers |
| `Plugins/Basic/BasicData.cc` | plugin | 126 | ordinary SVG shape descriptors, creates and handlers |
| `Plugins/Basic/BasicData.hh` | plugin | 13 | ordinary SVG shape descriptors, creates and handlers |
| `Plugins/Basic/BasicDescriptors.hh` | plugin | 221 | ordinary SVG shape descriptors, creates and handlers |
| `Plugins/Basic/BasicOperations.cc` | plugin | 41 | ordinary SVG shape descriptors, creates and handlers |
| `Plugins/Basic/BasicOperations.hh` | plugin | 10 | ordinary SVG shape descriptors, creates and handlers |
| `Plugins/Basic/BasicSet.cc` | plugin | 286 | ordinary SVG shape descriptors, creates and handlers |
| `Plugins/Basic/BasicSet.hh` | plugin | 11 | ordinary SVG shape descriptors, creates and handlers |
| `Plugins/Basic/BasicTypes.cc` | plugin | 59 | ordinary SVG shape descriptors, creates and handlers |
| `Plugins/Basic/BasicTypes.hh` | plugin | 35 | ordinary SVG shape descriptors, creates and handlers |
| `Plugins/Box/BoxCommand.cc` | plugin | 183 | box type, command, projector and property handler |
| `Plugins/Box/BoxCommon.hh` | plugin | 51 | box type, command, projector and property handler |
| `Plugins/Box/BoxPlugin.cc` | plugin | 116 | box type, command, projector and property handler |
| `Plugins/Box/BoxProjection.cc` | plugin | 115 | box type, command, projector and property handler |
| `Plugins/Box/BoxProperties.cc` | plugin | 249 | box type, command, projector and property handler |
| `Plugins/Common/CompositeSupport.hh` | plugin | 135 | unclassified production source |
| `Plugins/Common/StructuralIntent.hh` | plugin | 215 | unclassified production source |
| `Plugins/Directory/Directory.cc` | plugin | 46 | directory command and filesystem intent |
| `Plugins/Match/MatchCommand.cc` | plugin | 150 | match type, command, projector and property handler |
| `Plugins/Match/MatchCommon.hh` | plugin | 47 | match type, command, projector and property handler |
| `Plugins/Match/MatchPlugin.cc` | plugin | 107 | match type, command, projector and property handler |
| `Plugins/Match/MatchProjection.cc` | plugin | 108 | match type, command, projector and property handler |
| `Plugins/Match/MatchProperties.cc` | plugin | 279 | match type, command, projector and property handler |
| `Plugins/Star/Star.cc` | plugin | 83 | global dirty-star brief decorator |
| `Plugins/Stats/Stats.cc` | plugin | 156 | read-only stats command |
| `Protocol/include/DataKind.hh` | core | 42 | closed backend intents, events, views and refusals |
| `Protocol/include/EditAttributes.hh` | core | 113 | closed backend intents, events, views and refusals |
| `Protocol/include/EditSelectors.hh` | core | 26 | closed backend intents, events, views and refusals |
| `Protocol/include/Event.hh` | core | 222 | closed backend intents, events, views and refusals |
| `Protocol/include/Intent.hh` | core | 139 | closed backend intents, events, views and refusals |
| `Protocol/include/IntentCatalog.hh` | core | 189 | closed backend intents, events, views and refusals |
| `Protocol/include/NodeRef.hh` | core | 18 | closed backend intents, events, views and refusals |
| `Protocol/include/Outcome.hh` | core | 48 | closed backend intents, events, views and refusals |
| `Protocol/include/Protocol.hh` | core | 21 | closed backend intents, events, views and refusals |
| `Protocol/include/Refusal.hh` | core | 199 | closed backend intents, events, views and refusals |
| `Protocol/include/SvgDiagnostic.hh` | core | 37 | closed backend intents, events, views and refusals |
| `Protocol/include/View.hh` | core | 111 | closed backend intents, events, views and refusals |
| `Ui/include/IntentParser.hh` | core | 63 | text syntax, rendering and command tables |
| `Ui/include/Rendering.hh` | core | 19 | text syntax, rendering and command tables |
| `Ui/src/Command.cc` | core | 112 | text syntax, rendering and command tables |
| `Ui/src/Command.hh` | core | 82 | text syntax, rendering and command tables |
| `Ui/src/Commands/AddTo.cc` | core | 15 | text syntax, rendering and command tables |
| `Ui/src/Commands/Back.cc` | core | 15 | text syntax, rendering and command tables |
| `Ui/src/Commands/Canvas.cc` | core | 27 | text syntax, rendering and command tables |
| `Ui/src/Commands/Checkout.cc` | core | 50 | text syntax, rendering and command tables |
| `Ui/src/Commands/Delete.cc` | core | 17 | text syntax, rendering and command tables |
| `Ui/src/Commands/Front.cc` | core | 17 | text syntax, rendering and command tables |
| `Ui/src/Commands/Group.cc` | core | 22 | text syntax, rendering and command tables |
| `Ui/src/Commands/Help.cc` | core | 23 | text syntax, rendering and command tables |
| `Ui/src/Commands/History.cc` | core | 36 | text syntax, rendering and command tables |
| `Ui/src/Commands/Init.cc` | core | 19 | text syntax, rendering and command tables |
| `Ui/src/Commands/Move.cc` | core | 21 | text syntax, rendering and command tables |
| `Ui/src/Commands/Read.cc` | core | 17 | text syntax, rendering and command tables |
| `Ui/src/Commands/Redo.cc` | core | 14 | text syntax, rendering and command tables |
| `Ui/src/Commands/Save.cc` | core | 18 | text syntax, rendering and command tables |
| `Ui/src/Commands/Scale.cc` | core | 22 | text syntax, rendering and command tables |
| `Ui/src/Commands/Show.cc` | core | 25 | text syntax, rendering and command tables |
| `Ui/src/Commands/Tree.cc` | core | 29 | text syntax, rendering and command tables |
| `Ui/src/Commands/Undo.cc` | core | 15 | text syntax, rendering and command tables |
| `Ui/src/Commands/Ungroup.cc` | core | 15 | text syntax, rendering and command tables |
| `Ui/src/Commands/Zoom.cc` | core | 18 | text syntax, rendering and command tables |
| `Ui/src/Commands.hh` | core | 28 | text syntax, rendering and command tables |
| `Ui/src/CommandSelectors.hh` | core | 118 | text syntax, rendering and command tables |
| `Ui/src/Create.cc` | core | 32 | text syntax, rendering and command tables |
| `Ui/src/Create.hh` | core | 5 | text syntax, rendering and command tables |
| `Ui/src/IntentParser.cc` | core | 156 | text syntax, rendering and command tables |
| `Ui/src/main.cc` | assembly | 5 | CLI composition root and plugin assembly |
| `Ui/src/Quoting.hh` | core | 28 | text syntax, rendering and command tables |
| `Ui/src/Rendering.cc` | core | 299 | text syntax, rendering and command tables |
| `Ui/src/RenderingHistory.cc` | core | 154 | text syntax, rendering and command tables |
| `Ui/src/Session.cc` | assembly | 368 | CLI composition root and plugin assembly |
| `Ui/src/Session.hh` | assembly | 3 | CLI composition root and plugin assembly |
| `Ui/src/Set.cc` | core | 25 | text syntax, rendering and command tables |
| `Ui/src/Set.hh` | core | 8 | text syntax, rendering and command tables |
| `Ui/src/SvgValue.cc` | core | 35 | text syntax, rendering and command tables |
| `Ui/src/SvgValue.hh` | core | 42 | text syntax, rendering and command tables |
| `Ui/src/Syntax.cc` | core | 66 | text syntax, rendering and command tables |
| `Ui/src/Syntax.hh` | core | 45 | text syntax, rendering and command tables |
