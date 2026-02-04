const state = {
  endpoint: "/api/snapshot",
};

function formatTime(stamp) {
  if (!Number.isFinite(stamp)) return "n/a";
  return new Date(stamp * 1000).toLocaleTimeString();
}

function renderStats(snapshot) {
  const stats = document.getElementById("stats");
  const nodes = snapshot.nodes?.length ?? 0;
  const topics = snapshot.topics?.length ?? 0;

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
    container.innerHTML = '<p class="empty">No topics discovered yet.</p>';
    return;
  }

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
    const res = await fetch(state.endpoint, { cache: "no-store" });
    if (!res.ok) throw new Error(`HTTP ${res.status}`);
    const snapshot = await res.json();
    renderStats(snapshot);
    renderTopics(snapshot);
  } catch (error) {
    document.getElementById("topics").innerHTML = `<p class="empty">Failed to load snapshot: ${error.message}</p>`;
  }
}

refresh();
setInterval(refresh, 1000);
