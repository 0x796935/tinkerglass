<script lang="ts">
  import { onMount } from "svelte";
  import { resolve } from "$app/paths";
  import { app } from "#web/app.svelte.ts";
  import { device } from "#core/contract.ts";
  import type { Manifest, ModMaturity } from "#core/mod/manifest.ts";
  import type { InstalledMod } from "#core/mod/installed.ts";
  import { listKnownMods, type CatalogMod, type KnownMod } from "#web/mod-proxy.ts";
  import { availableUpdates, catalogChoices, catalogReleases, compatibleManifest, filterMods, isInstalledRelease, modSelectionKey, modVariantKey, versionOptions, LOCAL_VERSION, type ListedMod } from "#web/mod-catalog.ts";
  import AvailableMod from "./AvailableMod.svelte";
  import { TRUST_POLICY, type TrustFilter } from "#core/mod/trust.ts";
  import ErrorNote from "./ErrorNote.svelte";
  import Icon from "./Icon.svelte";

  type LocalMod = { id: string; directory: string; manifest?: Manifest };
  let { onselect, onversion, onkeep, selectedVariants = {}, disabled = false, selected = [], revision = 0, locals = [], selectedLocal = [], onselectLocal, browseAllWhenDisconnected = false, installed = [], removed = [], onselectInstalled }: {
    onselect?: (mod: KnownMod, selected: boolean) => void; onversion?: (mod: KnownMod) => void;
    onkeep?: (id: string) => void;
    selectedVariants?: Record<string, string>; disabled?: boolean; selected?: string[]; revision?: number;
    locals?: LocalMod[]; selectedLocal?: string[]; onselectLocal?: (id: string) => void;
    browseAllWhenDisconnected?: boolean;
    installed?: InstalledMod[]; removed?: string[]; onselectInstalled?: (id: string, selected: boolean) => void;
  } = $props();
  let mods = $state<CatalogMod[]>([]);
  const firmwareVersion = $derived(app.fw?.version ?? "");
  const sdk = $derived(app.bundle?.meta.sdk ?? device.sdk);
  let variants = $state<Record<string, string>>({});
  let loading = $state(true);
  let error = $state("");
  let query = $state("");
  let origin = $state<"all" | "local" | "remote" | "installed" | "updates">("all");
  let status = $state<"all" | ModMaturity>("all");
  let trust = $state<TrustFilter>("all");
  let sort = $state<"name" | "stars" | "downloads" | "attestations" | "author">("name");
  let loadRevision = 0;
  const permitted = $derived(mods.filter((mod) => app.allowUntrusted || mod.trusted));
  const choices = $derived(catalogChoices(mods, installed, app.allowUntrusted, device.platform, firmwareVersion, browseAllWhenDisconnected, sdk));
  const installedVariants = $derived(Object.fromEntries(choices.filter((mod) => isInstalledRelease(mod, installed))
    .map((mod) => [modSelectionKey(mod), modVariantKey(mod)])));
  function versionsFor(mod: KnownMod) {
    return choices.filter((choice) => choice.source.url === mod.source.url && choice.id === mod.id);
  }
  function chooseVersion(mod: KnownMod) {
    variants = { ...variants, [modSelectionKey(mod)]: modVariantKey(mod) };
    if (selectedLocal.includes(mod.id)) onselect?.(mod, false);
    else onversion?.(mod);
  }
  const available = $derived.by<ListedMod[]>(() => {
    const localMods = locals.filter((mod) => app.allowUntrusted && !!mod.manifest && compatibleManifest(mod.manifest, device.platform, firmwareVersion, browseAllWhenDisconnected, sdk));
    const remote = !loading && !error ? catalogReleases(choices, { ...variants, ...installedVariants, ...selectedVariants }) : [];
    return [
      // a local checkout of a listed mod is one more version in that mod's dropdown
      ...localMods.filter((mod) => !remote.some((item) => item.id === mod.id))
        .map((mod): ListedMod => ({ kind: "local", mod })),
      ...(app.allowUntrusted && onselectInstalled ? installed.filter((mod) => !permitted.some((item) =>
        item.id === mod.id && item.source.url === mod.release?.identity.source &&
        item.tag === mod.release.identity.tag && item.sha256 === mod.release.identity.sha256))
        .map((mod): ListedMod => ({ kind: "installed", mod })) : []),
      ...remote.map((mod): ListedMod => ({ kind: "remote", mod, local: localMods.find((item) => item.id === mod.id) })),
    ];
  });
  function previousOf(item: ListedMod) {
    return item.kind === "remote"
      ? installed.find((mod) => mod.id === item.mod.id && mod.release?.identity.source === item.mod.source.url) : undefined;
  }
  const stateFiltered = $derived(origin === "installed"
    ? available.filter((item) => item.kind === "installed" || !!previousOf(item) || item.kind === "local" && installed.some((mod) => mod.id === item.mod.id))
    : origin === "updates"
      ? available.filter((item) => { const previous = previousOf(item); return item.kind === "remote" && !!previous && availableUpdates(previous, versionsFor(item.mod)).length > 0; })
      : available);
  const visible = $derived(filterMods(stateFiltered, query, origin === "installed" || origin === "updates" ? "all" : origin, status, sort, "all", trust));
  const filtered = $derived(!!query.trim() || origin !== "all" || status !== "all" || trust !== "all");
  function itemSelected(item: ListedMod): boolean {
    const id = item.mod.id;
    const other = (key: string | null) => selected.some((value) => value !== key && value.endsWith(`\0${id}`));
    if (item.kind === "local") return selectedLocal.includes(id);
    if (item.kind === "installed") return !removed.includes(id) && !selectedLocal.includes(id) && !other(null);
    const key = modSelectionKey(item.mod);
    return !!item.local && selectedLocal.includes(id) || selected.includes(key) ||
      !!installedVariants[key] && !removed.includes(id) && !selectedLocal.includes(id) && !other(key);
  }
  // what select all acts on: the shown mods that can be toggled, one per mod ID
  const toggleable = $derived.by(() => {
    const ids = new Set<string>();
    return visible.filter((item) => {
      const handler = item.kind === "local" ? onselectLocal : item.kind === "installed" ? onselectInstalled : onselect || onselectLocal;
      if (!handler || ids.has(item.mod.id) || item.kind === "remote" && item.mod.yanked !== undefined && !itemSelected(item)) return false;
      ids.add(item.mod.id);
      return true;
    });
  });
  const anySelected = $derived(toggleable.some(itemSelected));
  const allSelected = $derived(toggleable.every(itemSelected));
  function toggleAll(select: boolean) {
    for (const item of toggleable.filter((entry) => itemSelected(entry) !== select)) {
      const id = item.mod.id;
      if (item.kind === "local") onselectLocal?.(id);
      else if (item.kind === "installed") onselectInstalled?.(id, itemSelected(item));
      else if (item.local && selectedLocal.includes(id)) onselectLocal?.(id);
      else onselect?.(item.mod, itemSelected(item));
    }
  }
  const selectedCount = $derived(available.filter(itemSelected).length);
  function resetFilters() { query = ""; origin = "all"; status = "all"; trust = "all"; }

  async function load() {
    const current = ++loadRevision;
    loading = true; error = "";
    try {
      const result = await listKnownMods();
      if (current === loadRevision) mods = result;
    } catch (e) {
      if (current === loadRevision) error = e instanceof Error ? e.message : String(e);
    } finally {
      if (current === loadRevision) loading = false;
    }
  }
  onMount(() => { void load(); });
  $effect(() => { if (revision) void load(); });
</script>

<p class="small muted">By default, only mods built in the {TRUST_POLICY.org} organization or trusted by maintainers are shown. Mods run with device privileges.</p>
{#if browseAllWhenDisconnected && !firmwareVersion}<p class="small muted">Connect goggles to filter by firmware compatibility.</p>{/if}
<div class="catalog-controls">
  <label>Search mods
    <input type="search" bind:value={query} placeholder="Name, author, description…" />
  </label>
  <label>Source
    <select bind:value={origin}>
      <option value="all">All sources</option><option value="local">Local</option><option value="remote">Remote</option>
      <option value="installed">Installed</option><option value="updates">Update available</option>
    </select>
  </label>
  <label>Stability
    <select bind:value={status}>
      <option value="all">All mods</option><option value="stable">Stable</option>
      <option value="alpha">Alpha</option><option value="beta">Beta</option><option value="eol">End of life</option>
    </select>
  </label>
  <label>Trust
    <select bind:value={trust}>
      <option value="all">Any</option>
      <option value="provenance">Built by GitHub Actions</option>
      <option value="org">Built by tinkerglass</option>
      <option value="maintainer">Trusted by maintainers</option>
    </select>
  </label>
  <label>Sort by
    <select bind:value={sort}>
      <option value="name">Name</option><option value="stars">Stars</option><option value="downloads">Downloads</option><option value="attestations">Attestations</option>
      <option value="author">Author</option>
    </select>
  </label>
</div>
{#if loading}<p class="empty small muted" role="status">Loading known mods…</p>
{:else if error}<ErrorNote title="Could not load the mods" text={error} onretry={load} />
{:else if !available.length}<p class="empty small muted" role="status">No mods available.</p>
{/if}
{#if available.length}
  <div class="list-head">
    <div class="chips">
      <span class="chip" aria-live="polite"><Icon name="filter" size={16} /> Showing {visible.length} of {available.length} mods</span>
      {#if selectedCount}<span class="chip accent"><Icon name="check" size={16} /> {selectedCount} {selectedCount === 1 ? "mod" : "mods"} selected</span>{/if}
    </div>
    <div class="actions">
      {#if filtered}
        <button type="button" class="tool" onclick={resetFilters}><Icon name="refresh" size={16} /> Reset filters</button>
      {/if}
      {#if toggleable.length && !allSelected}
        <button type="button" class="tool" {disabled} onclick={() => toggleAll(true)}><Icon name="checks" size={16} /> Select all</button>
      {/if}
      {#if anySelected}
        <button type="button" class="tool" {disabled} onclick={() => toggleAll(false)}><Icon name="close" size={16} /> Deselect all</button>
      {/if}
    </div>
  </div>
{/if}
{#if available.length && !visible.length}<p class="empty small muted" role="status">No mods match these filters.</p>{/if}
{#if visible.length}
  <ul class="mods" aria-label="Available mods">
    {#each visible as item (item.kind === "local" ? `local:${item.mod.id}` : item.kind === "installed" ? `installed:${item.mod.id}` : `remote:${modSelectionKey(item.mod)}`)}
      <li>
        {#if item.kind === "local"}
          <AvailableMod id={item.mod.id} manifest={item.mod.manifest} local selected={selectedLocal.includes(item.mod.id)}
            versions={versionOptions([], () => false, item.mod)} versionValue={LOCAL_VERSION}
            detailHref={resolve("/mod/local/[[dir]]", item.mod.directory ? { dir: encodeURIComponent(item.mod.directory) } : {})}
            {disabled} onselect={onselectLocal ? () => onselectLocal?.(item.mod.id) : undefined} />
        {:else if item.kind === "installed"}
          {@const isSelected = itemSelected(item)}
          <AvailableMod id={item.mod.id} version={item.mod.version} manifest={item.mod.release?.manifest ?? item.mod.local?.meta.manifest}
            local={!!item.mod.local} selected={isSelected} {disabled}
            onselect={() => onselectInstalled?.(item.mod.id, isSelected)} />
        {:else}
          {@const key = modSelectionKey(item.mod)}
          {@const previous = installed.find((mod) => mod.id === item.mod.id && mod.release?.identity.source === item.mod.source.url)}
          {@const updates = previous ? availableUpdates(previous, versionsFor(item.mod)) : []}
          {@const localSelected = !!item.local && selectedLocal.includes(item.mod.id)}
          {@const isSelected = itemSelected(item)}
          <AvailableMod id={item.mod.id} manifest={item.mod.manifest} source={item.mod.source}
            tag={item.mod.tag} stars={item.mod.stars} downloads={item.mod.downloads} attestations={item.mod.attestations}
            trust={item.mod.trust}
            versions={versionOptions(versionsFor(item.mod), (release) => isInstalledRelease({ ...item.mod, ...release }, installed), item.local)}
            versionValue={localSelected ? LOCAL_VERSION : modVariantKey(item.mod)}
            onversion={(variant) => {
              if (variant === LOCAL_VERSION) {
                if (item.local && !localSelected) onselectLocal?.(item.mod.id);
                return;
              }
              const mod = versionsFor(item.mod).find((choice) => modVariantKey(choice) === variant);
              if (mod) chooseVersion(mod);
            }}
            detailHref={`${resolve("/mod/[host]/[owner]/[repo]/[tag]", { host: new URL(item.mod.source.url).hostname, owner: item.mod.source.owner, repo: item.mod.source.repo, tag: item.mod.tag })}?mod=${encodeURIComponent(item.mod.id)}&sha256=${item.mod.sha256}`}
            yanked={item.mod.yanked} selected={isSelected} {disabled}
            onselect={localSelected ? () => onselectLocal?.(item.mod.id) : onselect ? () => onselect?.(item.mod, isSelected) : undefined}>
            {#if isSelected && !localSelected && selectedVariants[key] && selectedVariants[key] !== modVariantKey(item.mod)}
              <ErrorNote title="Version unavailable" text="Selected release variant is no longer available or compatible. Select another version." />
              <button type="button" {disabled} onclick={() => chooseVersion(item.mod)}><Icon name="refresh" size={16} /> Use {item.mod.tag}</button>
            {/if}
            {#if onkeep && previous && updates.length && isSelected}
              <div class="update">
                <p class="small">Update available: {updates[0].version} (installed: {previous.version})</p>
                <div class="row">
                  <button type="button" {disabled} aria-pressed={!selectedVariants[key]} onclick={() => onkeep?.(previous.id)}><Icon name="check" size={16} /> Keep {previous.version}</button>
                  {#if updates.length === 1}
                    <button type="button" {disabled} aria-pressed={selectedVariants[key] === modVariantKey(updates[0])}
                      onclick={() => chooseVersion(updates[0])}><Icon name="download" size={16} /> Install {updates[0].version}</button>
                  {:else}
                    <span class="small">Choose an update variant above.</span>
                  {/if}
                </div>
              </div>
            {/if}
          </AvailableMod>
        {/if}
      </li>
    {/each}
  </ul>
{/if}

<style>
  .catalog-controls { display: grid; grid-template-columns: minmax(200px, 2fr) repeat(4, minmax(135px, 1fr)); gap: 12px; }
  .catalog-controls label { display: grid; gap: 5px; font-size: 13px; font-weight: 620; min-width: 0; }
  .catalog-controls input, .catalog-controls select { width: 100%; min-width: 0; }
  .catalog-controls input { font: inherit; font-size: 15px; padding: 9px 11px; border-radius: 10px;
    border: 1px solid var(--line-strong); background: var(--surface); color: var(--ink); }
  .list-head { display: flex; flex-wrap: wrap; align-items: center; justify-content: space-between; gap: 10px; }
  .chips, .actions { display: flex; flex-wrap: wrap; align-items: center; gap: 8px; }
  .tool, .chip { min-height: 34px; padding: 6px 12px; border-radius: 10px; font: 620 13px/1 var(--f-ui); gap: 6px; }
  .chip { display: inline-flex; align-items: center; border: 1px solid var(--line); background: var(--surface-2); color: var(--muted); }
  .chip.accent { border-color: color-mix(in srgb, var(--accent) 35%, transparent); background: var(--accent-soft); color: var(--accent); }
  @media (max-width: 700px) {
    .catalog-controls { grid-template-columns: repeat(2, minmax(0, 1fr)); }
      .catalog-controls label:first-child { grid-column: 1 / -1; }
    .catalog-controls input { font-size: 16px; }
  }
  .mods { list-style: none; margin: 0; padding: 0; display: grid; gap: 14px;
    grid-template-columns: repeat(auto-fit, minmax(min(290px, 100%), 1fr)); }
  .empty { display: grid; justify-items: start; gap: 10px; padding: 18px; border: 1px dashed var(--line-strong);
    border-radius: var(--r); background: var(--surface); }
  .update { display: grid; gap: 8px; }
</style>
