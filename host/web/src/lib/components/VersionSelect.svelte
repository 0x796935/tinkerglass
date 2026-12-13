<script lang="ts">
  // The version dropdown of a mod, shared by the catalog cards and the detail page.
  import type { VersionOption } from "#web/mod-catalog.ts";

  let { options, value, onchange, disabled = false }: {
    options: VersionOption[];
    value: string;
    onchange?: (value: string) => void;
    disabled?: boolean;
  } = $props();
</script>

{#if options.length}
  <label class="version">Version
    <select {value} onchange={(event) => onchange?.(event.currentTarget.value)} {disabled}>
      {#each options as option (option.value)}
        <option value={option.value} disabled={option.disabled}>{option.label}</option>
      {/each}
    </select>
  </label>
{/if}

<style>
  .version { position: relative; z-index: 2; display: grid; gap: 5px; font-size: 13px; font-weight: 620; }
</style>
