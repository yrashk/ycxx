# Embedding

This guide covers embedding ycxx's query engine or compiler in your own program.

## Embed the query engine or compiler

Build the components as static or shared libraries with CMake. Choose libycxx or GCC's system
libstdc++ for the host build.

See the component APIs and examples in the [embedder guide](../EMBEDDING.md).
