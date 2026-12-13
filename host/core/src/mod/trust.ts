import proxyContract from "../../../../contract/mod-proxy.json" with { type: "json" };
import { decodeStatement, GITHUB_ACTIONS_ISSUER, verifyAttestation, type AttestationVerdict } from "../sigstore.ts";
import type { ModSource } from "./source.ts";

/**
 * What the attestations of one archive prove. `provenance`: the source repository's own GitHub
 * Actions run built it at the release tag. `org`: the same, in the tinkerglass organization.
 * `maintainer`: any attestation signed by a workflow of a tinkerglass maintainer's account, which
 * also lets a maintainer vouch for a repository that is not theirs.
 */
export interface ModTrust {
  provenance: boolean;
  org: boolean;
  maintainer: boolean;
}

export type TrustFilter = "all" | "provenance" | "org" | "maintainer";
export type TrustRole = Exclude<TrustFilter, "all">;

export interface TrustPolicy {
  org: string;
  maintainers: readonly string[];
}

export const TRUST_POLICY: TrustPolicy = {
  org: proxyContract.trusted_github_owner,
  maintainers: proxyContract.trusted_github_maintainers,
};

export const NO_TRUST: ModTrust = { provenance: false, org: false, maintainer: false };

const SLSA_PROVENANCE = "https://slsa.dev/provenance/v1";

/** Mods shown and installed by default: built in the organization or trusted by maintainers. */
export const isTrusted = (trust: ModTrust): boolean => trust.org || trust.maintainer;

export const matchesTrust = (trust: ModTrust, filter: TrustFilter): boolean =>
  filter === "all" || trust[filter];

export const TRUST_LABELS: Record<TrustRole, string> = {
  org: "Built by tinkerglass",
  maintainer: "Trusted by maintainers",
  provenance: "Built by GitHub Actions",
};

export function trustSummary(trust: ModTrust): string {
  const roles = (["org", "maintainer", "provenance"] as const).filter((role) => trust[role]);
  return roles.length ? roles.map((role) => TRUST_LABELS[role]).join(", ") : "no verified attestation";
}

/** Why a mod is, or is not, trusted: for a tooltip. */
export function trustReason(trust: ModTrust, attestations: number | null = null): string {
  const reasons: string[] = [];
  if (trust.org) reasons.push(`built by GitHub Actions in the ${TRUST_POLICY.org} organization`);
  if (trust.maintainer) reasons.push(`attested by a tinkerglass maintainer (${TRUST_POLICY.maintainers.join(", ")})`);
  if (isTrusted(trust)) return `Trusted: ${reasons.join("; ")}`;
  const found = attestations ? `${attestations} ${attestations === 1 ? "attestation" : "attestations"}, but none` : "no attestation";
  const built = trust.provenance ? "; it was built by GitHub Actions from its own repository" : "";
  return `Not trusted: ${found} from the ${TRUST_POLICY.org} organization or a tinkerglass maintainer${built}`;
}

function githubRepository(url: string | undefined): { owner: string; repo: string } | undefined {
  try {
    const parsed = new URL(url ?? "");
    const [owner, repo, ...rest] = parsed.pathname.replace(/\.git$/i, "").split("/").filter(Boolean);
    return parsed.hostname === "github.com" && owner && repo && !rest.length
      ? { owner: owner.toLowerCase(), repo: repo.toLowerCase() } : undefined;
  } catch { return undefined; }
}

export interface BundleTrust {
  verdict: AttestationVerdict;
  roles: TrustRole[];
}

/** Verify one bundle for an archive of `source` at `tag` and say what it vouches for. */
export async function assessBundle(
  bundle: unknown, source: ModSource, tag: string, digest: string, policy: TrustPolicy = TRUST_POLICY,
): Promise<BundleTrust> {
  const verdict = await verifyAttestation(bundle, digest);
  const identity = verdict.identity;
  if (!verdict.verified || !identity || identity.issuer !== GITHUB_ACTIONS_ISSUER) return { verdict, roles: [] };
  const signer = githubRepository(identity.repository);
  const home = githubRepository(source.url);
  const roles: TrustRole[] = [];
  const provenance = !!signer && !!home && signer.owner === home.owner && signer.repo === home.repo &&
    identity.ref === `refs/tags/${tag}` && decodeStatement(bundle).predicateType === SLSA_PROVENANCE;
  if (provenance) roles.push("provenance");
  if (provenance && signer.owner === policy.org.toLowerCase()) roles.push("org");
  if (signer && policy.maintainers.some((name) => name.toLowerCase() === signer.owner)) roles.push("maintainer");
  return { verdict, roles };
}

export async function assessTrust(
  bundles: readonly { bundle: unknown }[], source: ModSource, tag: string, digest: string, policy: TrustPolicy = TRUST_POLICY,
): Promise<{ trust: ModTrust; reasons: string[] }> {
  const trust: ModTrust = { ...NO_TRUST };
  const reasons: string[] = [];
  for (const { bundle } of bundles) {
    const { verdict, roles } = await assessBundle(bundle, source, tag, digest, policy);
    for (const role of roles) trust[role] = true;
    if (!verdict.verified) reasons.push(verdict.error ?? "not verified");
    else if (!roles.includes("org") && !roles.includes("maintainer")) {
      const signer = verdict.identity?.repository ?? verdict.identity?.issuer ?? "an unknown signer";
      reasons.push(roles.length
        ? `built by ${signer} itself, which is neither in ${policy.org} nor a maintainer's`
        : `signed by ${signer}, which is neither ${source.url}@${tag} nor a maintainer`);
    }
  }
  return { trust, reasons };
}

export class UntrustedModError extends Error {}

/** The error for an archive none of whose attestations make it trusted. */
export function untrustedError(source: ModSource, tag: string, reasons: readonly string[]): UntrustedModError {
  return new UntrustedModError(`${source.url}@${tag} is not trusted (${reasons.join("; ") || "no attestation stored"}); `
    + `by default only mods built in ${TRUST_POLICY.org} or trusted by maintainers are allowed`);
}
