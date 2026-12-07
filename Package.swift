// swift-tools-version: 5.9
import PackageDescription

let package = Package(
    name: "MultiMarkdown-7",
    products: [
        .library(name: "libMultiMarkdown7", targets: ["libMultiMarkdown7"])
    ],
    targets: [
        .target(
            name: "libMultiMarkdown7",
            path: "src",
            // Match the CMake library target. The CLI and generators are separate.
            sources: [
                "mmd_core.c",
                "mmd_scanner.c",
                "mmd_line_scanner.c",
                "mmd_node.c",
                "mmd_node_pool.c",
                "criticmarkup.c",
                "transclude.c",
                "toc_node.c",
                "base64.c",
                "char.c",
                "stack.c",
                "text_buffer.c",
                "mmd_tokenizer.c",
                "mmd_token_scanner.c",
                "mmd_span_parser.c",
                "mmd_utilities.c",
                "mmd_parser_hand_2.c",
                "read_ctx.c",
                "export/assets.c",
                "export/dc.c",
                "export/export_core.c",
                "export/write_ctx.c",
                "export/ast.c",
                "export/docx.c",
                "export/epub.c",
                "export/html.c",
                "export/latex.c",
                "export/outline.c",
                "export/textbundle.c",
                "export/toc.c",
                "import/outline.c",
                "import/html.c",
                "aho-corasick.c",
                "vector_line_node.c",
                "miniz.c",
                "yxml.c",
                "zip.c"
            ],
            publicHeadersPath: "swiftpm/include",
            cSettings: [
                .headerSearchPath("."),
                .headerSearchPath("export"),
                .headerSearchPath("import"),
                .headerSearchPath("swiftpm/private")
            ]
        )
    ],
    cLanguageStandard: .gnu11
)
