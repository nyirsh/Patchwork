package rpcs3_patch

import (
	"strings"
	"testing"

	"git.valtek.uk/HugeSpaceship/patchwork/tools/patch_generator"
)

var lbp3Site = patch_generator.ResourceURLSite{Load: 0x2F3978, Register: 5, SkipScheme: true, Branch: 0x2F3984, Format: 0x2F3AA0}

func values(entries []PatchEntry) []string {
	out := make([]string, len(entries))
	for i, e := range entries {
		out[i] = e.Type + " " + e.Value
	}
	return out
}

func TestResourceURLCave(t *testing.T) {
	entries, err := MakeResourceURLPatch(lbp3Site, "http://cdn.example.com/lbp/")
	if err != nil {
		t.Fatal(err)
	}
	// "cdn.example.com/lbp" and its 0: 20 bytes, 5 words
	want := []string{
		"calloc 9",
		"be32 0x48000005", // bl .+4
		"be32 0x7ca802a6", // mflr r5
		"be32 0x38a5000c", // addi r5, r5, 12
		"be32 0x48000018", // b .+24: past the 20 bytes
		"be32 0x63646e2e", "be32 0x6578616d", "be32 0x706c652e", "be32 0x636f6d2f", "be32 0x6c627000",
		"be32 0x4800011c", // b 0x2F3AA0, from 0x2F3984
	}
	if got := values(entries); strings.Join(got, "\n") != strings.Join(want, "\n") {
		t.Fatalf("got\n%s\nwant\n%s", strings.Join(got, "\n"), strings.Join(want, "\n"))
	}
	if entries[0].Address != 0x2F3978 || entries[1].Address != 0 || entries[len(entries)-1].Address != 0x2F3984 {
		t.Fatal("wrong addresses")
	}
}

func TestResourceURLKeepsScheme(t *testing.T) {
	// LBP1 appends "/r/<hash>" to the whole URL, and has no branch
	entries, err := MakeResourceURLPatch(patch_generator.ResourceURLSite{Load: 0x80F3C, Register: 3}, "http://a/b")
	if err != nil {
		t.Fatal(err)
	}
	want := []string{"calloc 7", "be32 0x48000005", "be32 0x7c6802a6", "be32 0x3863000c", "be32 0x48000010",
		"be32 0x68747470", "be32 0x3a2f2f61", "be32 0x2f620000"}
	if got := values(entries); strings.Join(got, "\n") != strings.Join(want, "\n") {
		t.Fatalf("got %v", got)
	}
}

func TestResourceURLRejected(t *testing.T) {
	for _, url := range []string{"https://cdn.example.com", "cdn.example.com", "http://" + strings.Repeat("a", 63)} {
		if _, err := MakeResourceURLPatch(lbp3Site, url); err == nil {
			t.Errorf("%q was accepted", url)
		}
	}
	if _, err := MakeResourceURLPatch(lbp3Site, "http://"+strings.Repeat("a", 62)); err != nil {
		t.Error(err)
	}
}
