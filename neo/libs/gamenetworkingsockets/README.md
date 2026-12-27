# Packets of GameNetworkingSockets

Protocol Buffers' compiler, `protoc`, made these C++ files from the descriptions of the packets in
[GameNetworkingSockets](https://github.com/ValveSoftware/GameNetworkingSockets) 1.6.1, which is under the license in
`LICENSE`. They are here so that the build doesn't have to download and run `protoc`. macOS on Apple Silicon refuses to
run the downloaded one, because it isn't signed.

They have to match the versions of both libraries in `neo/sys/cmake/NetworkLibraries.cmake`. After changing one of
them, get `protoc` from the [release](https://github.com/protocolbuffers/protobuf/releases) with the same version of
Protocol Buffers (21.12 for 3.21.12), and run this in the folder `src/common` of GameNetworkingSockets:

```
protoc --cpp_out=<this folder> steamnetworkingsockets_messages.proto steamnetworkingsockets_messages_certs.proto steamnetworkingsockets_messages_udp.proto
```

Then put the new SHA256 hashes of the three `.proto` files into `NetworkLibraries.cmake`. The build stops if they
don't match.
