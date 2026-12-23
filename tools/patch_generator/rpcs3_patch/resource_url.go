package rpcs3_patch

import (
	"encoding/binary"
	"fmt"
	"strings"

	"git.valtek.uk/HugeSpaceship/patchwork/tools/patch_generator"
)

// MaxResourceURLLength is the longest resource URL that fits: as the plugin's ResourceURL, the game
// formats it into a buffer sized for its own server
const MaxResourceURLLength = 69

// MakeResourceURLPatch makes a game fetch resources from url, at site.
//
// RPCS3 puts a calloc's code in memory of its own, at an address the patch can't know, so the URL is
// kept in the cave too, and found from the cave's own address:
//
//	bl   .+4            ; the link register gets the next instruction's address
//	mflr reg
//	addi reg, reg, 12   ; the URL, after the next instruction
//	b    past the URL   ; to the cave's branch back to site.Load + 4
//	<the URL, 0-terminated and padded to 4 bytes>
//
// Each site is in a function that has already saved the link register.
func MakeResourceURLPatch(site patch_generator.ResourceURLSite, url string) ([]PatchEntry, error) {
	url = strings.TrimSuffix(url, "/")
	if !strings.HasPrefix(url, "http://") {
		return nil, fmt.Errorf("resource_url %q has to start with http://", url)
	}
	if len(url) > MaxResourceURLLength {
		return nil, fmt.Errorf("resource_url %q is %d characters, and at most %d fit", url, len(url), MaxResourceURLLength)
	}
	if site.Load == 0 || site.Register == 0 || site.Register > 31 {
		// addi treats r0 as the number 0
		return nil, fmt.Errorf("invalid resource_url site %+v", site)
	}

	value := url
	if site.SkipScheme {
		value = strings.TrimPrefix(url, "http://")
	}
	text := append([]byte(value), 0)
	for len(text)%4 != 0 {
		text = append(text, 0)
	}

	reg := site.Register
	words := []uint32{
		0x48000005,                          // bl .+4
		0x7C0802A6 | reg<<21,                // mflr reg
		0x38000000 | reg<<21 | reg<<16 | 12, // addi reg, reg, 12
		0x48000000 | uint32(4+len(text)),    // b past the URL
	}
	for i := 0; i < len(text); i += 4 {
		words = append(words, binary.BigEndian.Uint32(text[i:i+4]))
	}

	entries := []PatchEntry{{Type: "calloc", Address: site.Load, Value: fmt.Sprintf("%d", len(words))}}
	for _, word := range words {
		entries = append(entries, PatchEntry{Type: "be32", Address: 0, Value: fmt.Sprintf("0x%08x", word)})
	}
	if site.Nop != 0 {
		entries = append(entries, PatchEntry{Type: "be32", Address: site.Nop, Value: "0x60000000"})
	}
	if site.Branch != 0 {
		branch := 0x48000000 | ((site.Format - site.Branch) & 0x3FFFFFC)
		entries = append(entries, PatchEntry{Type: "be32", Address: site.Branch, Value: fmt.Sprintf("0x%08x", branch)})
	}
	return entries, nil
}
