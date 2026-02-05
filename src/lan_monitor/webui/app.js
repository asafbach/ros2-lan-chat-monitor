const state = {
  // HTTP endpoint exposed by monitor_node's embedded bridge.
  endpoint: "/api/snapshot",
};

function formatTime(stamp) {
  // Number.isFinite rejects undefined/null/NaN before date formatting.
  if (!Number.isFinite(stamp)) return "n/a";
  // Snapshot stamp is seconds; Date expects milliseconds.
  return new Date(stamp * 1000).toLocaleTimeString();
}

function renderStats(snapshot) {
  // getElementById returns the container where cards are rendered.
  const stats = document.getElementById("stats");
  const nodes = snapshot.nodes?.length ?? 0;
  const topics = snapshot.topics?.length ?? 0;

  // innerHTML replaces previous cards in one DOM write.
  stats.innerHTML = `
    <article class="card"><h3>Nodes</h3><p>${nodes}</p></article>
    <article class="card"><h3>Topics</h3><p>${topics}</p></article>
    <article class="card"><h3>Last Update</h3><p>${formatTime(snapshot.stamp)}</p></article>
  `;
}

function renderTopics(snapshot) {
  const container = document.getElementById("topics");
  const topics = snapshot.topics ?? [];
  if (!topics.length) {
    // Show explicit empty state until discovery data arrives.
    container.innerHTML = '<p class="empty">No topics discovered yet.</p>';
    return;
  }

  // map + join builds one HTML string to avoid repeated append operations.
  container.innerHTML = topics
    .map(
      (topic) => `
      <article class="topic-card">
        <header>
          <h3>${topic.name}</h3>
          <p>${topic.type || "unknown type"}</p>
        </header>
        <p><strong>QoS:</strong> ${topic.reliability || "unknown"} / ${topic.durability || "unknown"}</p>
        <p><strong>Publishers:</strong> ${(topic.publishers ?? []).join(", ") || "none"}</p>
        <p><strong>Subscribers:</strong> ${(topic.subscribers ?? []).join(", ") || "none"}</p>
      </article>
    `,
    )
    .join("");
}

async function refresh() {
  try {
    // fetch performs HTTP GET; no-store bypasses browser cache for live polling.
    const res = await fetch(state.endpoint, { cache: "no-store" });
    if (!res.ok) throw new Error(`HTTP ${res.status}`);
    // res.json() parses response body into JS object using JSON contract.
    const snapshot = await res.json();
    renderStats(snapshot);
    renderTopics(snapshot);
  } catch (error) {
    // Render network/parser errors inline so UI remains debuggable.
    document.getElementById("topics").innerHTML = `<p class="empty">Failed to load snapshot: ${error.message}</p>`;
  }
}

// Initial load plus fixed-rate polling refresh.
refresh();
// setInterval repeatedly invokes refresh every 1000 ms.
setInterval(refresh, 1000);
