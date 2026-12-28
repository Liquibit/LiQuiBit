# LiQuiBit
Builds for all boards of LiQuiBit and their documentation

## Zephyr

The `zephyr` branch is also a Zephyr module, with the LiQuiBit boards
(`boards/liquibit`), the shared DASH7 node library (`lib/d7_node`) and the
applications `app/link7_basic` and `app/push7_button`.

### Workspace

```shell
west init -m https://github.com/LiQuiBit/LiQuiBit --mr zephyr liquibit-workspace
cd liquibit-workspace
west update
```

The manifest (`west.yml`) fetches Zephyr, from the `dash7` branch of the
LiQuiBit fork, and the Sub-IoT stack with its Zephyr integration, as the
`modules/lib/sub-iot` west project.

### Building

From the workspace directory:

```shell
west build -p -b link7 LiQuiBit/app/link7_basic
west build -p -b push7 LiQuiBit/app/push7_button     # PUSH7 revision 3
west build -p -b push7@2 LiQuiBit/app/push7_button   # PUSH7 revision 2
west flash
```

### Network test

`tests/d7_network` runs the gateway sample of Sub-IoT, `link7_basic` and
`push7_button` on `native_sim` over a simulated radio, presses their buttons
and checks that the gateway receives the files:

```shell
zephyr/scripts/twister -p native_sim/native/64 -T LiQuiBit/tests -T LiQuiBit/app
```

### Sub-IoT-Stack submodule

The `Sub-IoT-Stack` git submodule is only used by the legacy bare-metal
build (`CMakeLists.txt` at the top of this repository). Zephyr builds use the
Sub-IoT west project of the workspace instead.
