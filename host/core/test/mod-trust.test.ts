import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { test } from "node:test";
import { modSource } from "../src/mod/source.ts";
import { assessTrust, isTrusted, matchesTrust, NO_TRUST, TRUST_POLICY, trustReason, trustSummary } from "../src/mod/trust.ts";

const set = JSON.parse(readFileSync(new URL("./fixtures/attestation-set.json", import.meta.url), "utf8"));
const bundles = set.bundles.map((bundle: unknown) => ({ bundle }));
const doom = modSource("https://github.com/stv0g/tinkerglass-mod-doom");

test("the maintainers are hardcoded in the contract", () => {
  assert.deepEqual([...TRUST_POLICY.maintainers], ["zuim", "stv0g"]);
  assert.equal(TRUST_POLICY.org, "tinkerglass-org");
});

test("a build provenance attestation of the signing account's repository counts for that account", async () => {
  const { trust } = await assessTrust(bundles, doom, "v0.8.1", set.sha256);
  assert.deepEqual(trust, { provenance: true, org: false, maintainer: true });
  assert.equal(isTrusted(trust), true);
  assert.equal(trustSummary(trust), "Trusted by maintainers, Built by GitHub Actions");
  const organization = await assessTrust(bundles, doom, "v0.8.1", set.sha256, { org: "STV0G", maintainers: [] });
  assert.deepEqual(organization.trust, { provenance: true, org: true, maintainer: false });
  assert.equal(isTrusted(organization.trust), true);
});

test("provenance alone is not trusted by default; it must be for this repository and tag", async () => {
  const stranger = { org: "tinkerglass-org", maintainers: ["zuim"] };
  const { trust, reasons } = await assessTrust(bundles, doom, "v0.8.1", set.sha256, stranger);
  assert.deepEqual(trust, { provenance: true, org: false, maintainer: false });
  assert.equal(isTrusted(trust), false);
  assert.equal(matchesTrust(trust, "provenance"), true);
  assert.equal(matchesTrust(trust, "org"), false);
  assert.match(reasons[0], /built by https:\/\/github.com\/stv0g\/tinkerglass-mod-doom itself, which is neither in tinkerglass-org nor a maintainer/);
  assert.equal((await assessTrust(bundles, doom, "v0.8.2", set.sha256, stranger)).trust.provenance, false);
  assert.equal((await assessTrust(bundles, modSource("https://github.com/other/example"), "v0.8.1", set.sha256, stranger)).trust.provenance, false);
});

test("maintainers can vouch for a repository that is not theirs", async () => {
  const { trust } = await assessTrust(bundles, modSource("https://github.com/other/example"), "v0.8.1", set.sha256);
  assert.deepEqual(trust, { provenance: false, org: false, maintainer: true });
});

test("invalid or foreign attestations prove nothing", async () => {
  const wrong = await assessTrust(bundles, doom, "v0.8.1", "0".repeat(64));
  assert.deepEqual(wrong.trust, NO_TRUST);
  assert.match(wrong.reasons[0], /does not cover/);
  assert.deepEqual((await assessTrust([{ bundle: { nope: true } }], doom, "v0.8.1", set.sha256)).trust, NO_TRUST);
  assert.deepEqual((await assessTrust([], doom, "v0.8.1", set.sha256)).trust, NO_TRUST);
  assert.equal(trustSummary(NO_TRUST), "no verified attestation");
});

test("the trust tooltip says why", () => {
  assert.equal(trustReason({ provenance: true, org: true, maintainer: false }, 2),
    "Trusted: built by GitHub Actions in the tinkerglass-org organization");
  assert.equal(trustReason({ provenance: false, org: false, maintainer: true }),
    "Trusted: attested by a tinkerglass maintainer (zuim, stv0g)");
  assert.equal(trustReason(NO_TRUST), "Not trusted: no attestation from the tinkerglass-org organization or a tinkerglass maintainer");
  assert.equal(trustReason({ provenance: true, org: false, maintainer: false }, 1),
    "Not trusted: 1 attestation, but none from the tinkerglass-org organization or a tinkerglass maintainer; it was built by GitHub Actions from its own repository");
});
