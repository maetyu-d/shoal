# Dependencies

* [JUCE 8.0.12](https://github.com/juce-framework/JUCE/tree/29396c22c93392d6738e021b83196283d6e4d850), revision 29396c22c93392d6738e021b83196283d6e4d850. See [the framework notice](docs/licenses/JUCE.md) for AGPLv3 and commercial licensing options, including third-party code. Shoal uses JUCE under AGPLv3, and is itself released under the [AGPLv3](LICENSE).
* [nlohmann/json v3.11.3](https://github.com/nlohmann/json/tree/9cca280a4d0ccf0c08f47a99aa71d1b0e52f8d03), revision 9cca280a4d0ccf0c08f47a99aa71d1b0e52f8d03. Retain the [MIT notice](docs/licenses/nlohmann-json.MIT).

Local dependencies were checked out at these exact tag revisions. Both pins are opt-in CMake downloads. 

## Synthesis ports

* Peter Blasser / Shbobo LLC, [shbobo](https://github.com/pblasser/shbobo/tree/652fa52ce0e46e027d601f3a3ad5d82889b6f8d6). Later operators use revision 0bb75845bf951015bbfbabb5dbc4ae91d8e1cba4. The signed Wanilla routines in Shoal are C++ adaptations of the Shnth sound engine. See [MIT notice](docs/licenses/shbobo-MIT.txt) and [Shmat notice](docs/licenses/shmat.txt).
* maetyu-d, [SHLsp_extended](https://github.com/maetyu-d/SHLsp_extended/tree/a0f0c62a745c25996c160fd8744f12937a186612), desktop preview engine. See [MIT notice](docs/licenses/SHLsp_extended-MIT.txt).
