# Hook Generator
This tool generates RPCS3 patches from patchwork binaries.
It uses the labels from the asm hooks in the patchwork binaries.

## Usage

```
hook-generator -input patchwork.prx -config /path/to/lbpdef.yamls -output patchwork_patch.yml
```

Then the patch yaml need to be added to the imported_patch.yml in RPCS3. It will add a "Patchwork Combined Patch",
which should contain the ASM patch for each game as it's own patch.

Each server in `servers.yaml` gets a patch of its own. A server's `resource_url` makes the game fetch
resources (`/r/<hash>`) from there: each game definition's `resource_url` section says where the game
forms their URLs, and the patch puts a code cave there that holds the URL.
