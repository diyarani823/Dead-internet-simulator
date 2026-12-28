const $ = selector => document.querySelector(selector);

let state;
let actingId = 1;
let limit = 6;
let toastTimer;

const pageNames = {
    dashboard: "Overview",
    accounts: "Accounts",
    activity: "Activity feed",
    simulation: "Simulation",
    analysis: "Bot analysis",
    network: "Network graph"
};

const photoNames = {
    "future-garden": ["Aster Gardens", "Bio-architecture"],
    "future-city": ["Orbital District", "Megacity"],
    "future-street": ["Neon District", "Urban transit"],
    "future-ship": ["Deep-space Cruiser", "Spaceflight"],
    "future-explorer": ["First Light", "Exploration"],
    "live-mountain": ["Mountain lake", "Nature"],
    "live-kyoto": ["Kyoto streets", "Travel"],
    "live-tokyo": ["Tokyo at night", "City life"],
    "live-coast": ["Italian coast", "Travel"],
    "live-lake": ["Turquoise lake", "Nature"],
    "live-stars": ["Mountain stars", "Night skies"],
    "live-beach": ["Beach sunset", "Coastlines"],
    "live-festival": ["Festival lights", "Music"],
    "live-paint": ["Color study", "Art"],
    "live-flowers": ["Wildflowers", "Botanical"],
    "live-sunset": ["Sunrise hills", "Nature"]
};

function escapeHtml(value) {
    return String(value).replace(/[&<>"']/g, char => ({
        "&": "&amp;",
        "<": "&lt;",
        ">": "&gt;",
        '"': "&quot;",
        "'": "&#39;"
    }[char]));
}

function toast(message) {
    const box = $("#toast");
    box.textContent = message;
    box.classList.add("show");

    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => {
        box.classList.remove("show");
    }, 3000);
}

async function api(path, fields) {
    const options = fields === undefined
        ? {}
        : {
            method: "POST",
            body: new URLSearchParams(fields)
        };

    const response = await fetch(path, options);
    const data = await response.json();

    if (!response.ok) {
        throw new Error(data.error || "Request failed");
    }

    return data;
}

async function change(path, fields) {
    try {
        const data = await api(path, fields);

        if (Array.isArray(data.accounts)) {
            state = data;
            render();
        }

        toast(data.message || "Workspace updated");
        return true;
    } catch (error) {
        toast(error.message);
        return false;
    }
}

function account(id) {
    return state.accounts.find(a => a.id === Number(id));
}

function avatar(id) {
    const number = (Number(id) - 1) % 8 + 1;
    return `
        <span class="avatar">
            <img src="/photos/studio/avatar${number}.jpg" alt="">
        </span>
    `;
}

function showPage() {
    let page = location.hash.slice(1);

    if (!Object.hasOwn(pageNames, page)) {
        page = "dashboard";
    }

    document.querySelectorAll(".page").forEach(section => {
        section.hidden = section.id !== page;
    });

    document.querySelectorAll("[data-page]").forEach(link => {
        link.classList.toggle("active", link.dataset.page === page);
    });

    $("#breadcrumb").textContent = pageNames[page];
    window.scrollTo(0, 0);
}

function metric(label, value) {
    return `
        <div class="metric">
            <small>${escapeHtml(label)}</small>
            <strong>${escapeHtml(value)}</strong>
        </div>
    `;
}

function renderMetrics() {
    const c = state.counts;

    $("#hero-accounts").textContent = c.accounts;
    $("#hero-interactions").textContent = c.interactions;
    $("#hero-flagged").textContent = c.flagged;

    $("#metrics").innerHTML =
        metric("Accounts", c.accounts) +
        metric("Posts", c.posts) +
        metric("Interactions", c.interactions) +
        metric("Flagged", c.flagged);

    $("#status-detail").textContent =
        state.config.accounts + " accounts · seed " + state.config.seed;
}

function renderFeed() {
    const query = $("#search").value.toLowerCase().trim();

    const posts = [...state.posts]
        .sort((a, b) => {
            const aNew = a.id > state.config.accounts;
            const bNew = b.id > state.config.accounts;

            if (aNew !== bNew) return Number(bNew) - Number(aNew);
            return aNew ? b.id - a.id : a.id - b.id;
        })
        .filter(post => {
            const author = account(post.author);
            return (
                post.text + " " +
                author.displayName + " " +
                author.username
            ).toLowerCase().includes(query);
        });

    $("#feed").innerHTML = posts.slice(0, limit).map(post => {
        const author = account(post.author);
        const events = state.interactions.filter(
            e => e.postId === post.id
        );

        const likes = events.filter(e => e.type === "like");
        const comments = events.filter(e => e.type === "comment");
        const shares = events.filter(e => e.type === "share");
        const liked = likes.some(e => e.actor === actingId);

        const photo = post.photo;
        const scene = photoNames[photo] || ["Photo", "Community"];
        const src = photo.startsWith("u")
            ? "/uploads/" + encodeURIComponent(photo)
            : "/photos/" + encodeURIComponent(photo) + ".jpg";

        return `
            <article class="post" data-id="${post.id}">
                <div class="post-head">
                    ${avatar(author.id)}
                    <div>
                        <div class="post-name">${escapeHtml(author.displayName)}</div>
                        <small>@${escapeHtml(author.username)}</small>
                    </div>
                    <span class="post-number">#${String(post.id).padStart(4, "0")}</span>
                </div>

                <div class="photo-wrap">
                    <img class="post-photo" src="${src}"
                         alt="${escapeHtml(scene[0])}" loading="lazy">
                    <span class="photo-label">${escapeHtml(scene[1])}</span>
                </div>

                <div class="post-body">
                    <div class="post-actions">
                        <button data-action="like"
                                class="${liked ? "like-active" : ""}"
                                aria-pressed="${liked}">
                            ${liked ? "♥" : "♡"} ${likes.length}
                        </button>
                        <button data-action="comment">◯ ${comments.length}</button>
                        <button data-action="share">↗ ${shares.length}</button>
                    </div>

                    <p class="caption">
                        <b>${escapeHtml(author.username)}</b>
                        ${escapeHtml(post.text)}
                    </p>

                    <div class="comment-panel" hidden>
                        ${comments.slice(-3).map(e => `
                            <p class="muted">
                                <b>${escapeHtml(account(e.actor).displayName)}</b>
                                ${escapeHtml(e.text)}
                            </p>
                        `).join("")}

                        <form class="comment-form">
                            <input name="text" maxlength="2000"
                                   placeholder="Write a comment..." required>
                            <button>Post</button>
                        </form>
                    </div>
                </div>
            </article>
        `;
    }).join("") || '<p class="muted">No matching posts.</p>';

    $("#more").hidden = posts.length <= limit;
}

function renderSelectors() {
    const options = state.accounts.map(a => `
        <option value="${a.id}">
            ${escapeHtml(a.displayName)} · @${escapeHtml(a.username)}
        </option>
    `).join("");

    for (const selector of [
        "#identity", "#post-author", "#event-actor", "#traversal-start"
    ]) {
        const select = $(selector);
        const previous = select.value;
        select.innerHTML = options;

        if (selector === "#identity" || selector === "#post-author") {
            select.value = actingId;
        } else {
            select.value = account(previous) ? previous : actingId;
        }
    }

    $("#event-post").innerHTML = state.posts.map(p => `
        <option value="${p.id}">
            #${p.id} · ${escapeHtml(account(p.author).displayName)}
        </option>
    `).join("");

    const current = account(actingId);

    $("#profile-summary").innerHTML = `
        ${avatar(current.id)}
        <div>
            <b>${escapeHtml(current.displayName)}</b>
            <small>@${escapeHtml(current.username)}</small>
        </div>
    `;
}

function renderInsights() {
    const sorted = [...state.accounts].sort((a, b) => b.score - a.score);

    $("#risk-list").innerHTML = sorted.slice(0, 4).map(a => `
        <div class="risk-row">
            ${avatar(a.id)}
            <div>
                <div class="risk-name">${escapeHtml(a.displayName)}</div>
                <small>${escapeHtml(a.reason)}</small>
            </div>
            <span class="score">${a.score}</span>
        </div>
    `).join("");

    const total = state.accounts.length;
    const groups = [
        state.accounts.filter(a => a.score < 35).length,
        state.accounts.filter(a => a.score >= 35 && a.score < 70).length,
        state.accounts.filter(a => a.score >= 70).length
    ];

    const colors = ["#55e5af", "#f3ad65", "#ff668e"];
    const labels = ["Low", "Medium", "High"];

    $("#risk-meter").innerHTML = groups.map((n, i) => `
        <i style="width:${100 * n / total}%; background:${colors[i]}"></i>
    `).join("");

    $("#risk-breakdown").innerHTML = groups.map((n, i) => `
        <div class="break-row">
            <span>${labels[i]}</span>
            <b>${(100 * n / total).toFixed(1)}%</b>
        </div>
    `).join("");
}

function renderTables() {
    $("#account-rows").innerHTML = state.accounts.map(a => `
        <tr>
            <td>${escapeHtml(a.displayName)}</td>
            <td>@${escapeHtml(a.username)}</td>
            <td>${a.score}</td>
        </tr>
    `).join("");

    $("#analysis-rows").innerHTML = [...state.accounts]
        .sort((a, b) => b.score - a.score)
        .map(a => `
            <tr>
                <td>${escapeHtml(a.displayName)}</td>
                <td>${a.score}</td>
                <td>${escapeHtml(a.reason)}</td>
            </tr>
        `).join("");

    $("#events").innerHTML = [...state.interactions]
        .reverse().slice(0, 50)
        .map(e => `
            <div class="event-row">
                <b>${escapeHtml(account(e.actor).displayName)}</b>
                · ${escapeHtml(e.type)} · Post #${e.postId}
                ${e.text ? " — " + escapeHtml(e.text) : ""}
            </div>
        `).join("") || '<p class="muted">No activity yet.</p>';

    const e = state.evaluation;
    const percent = n => (100 * n).toFixed(1) + "%";

    $("#evaluation").innerHTML =
        metric("Precision", percent(e.precision)) +
        metric("Recall", percent(e.recall)) +
        metric("F1 score", percent(e.f1)) +
        metric("Accuracy", percent(e.accuracy));
}

function graphMarkup(accounts, width, height, maxEdges) {
    const positions = new Map();

    accounts.forEach((a, index) => {
        const angle = index * 2.399963;
        const radius = Math.sqrt((index + 1) / accounts.length);

        positions.set(a.id, [
            width / 2 + width * .43 * radius * Math.cos(angle),
            height / 2 + height * .40 * radius * Math.sin(angle)
        ]);
    });

    let markup = "";
    let count = 0;

    for (const [a, b] of state.edges) {
        if (!positions.has(a) || !positions.has(b)) continue;
        if (count >= maxEdges) break;

        const [x1, y1] = positions.get(a);
        const [x2, y2] = positions.get(b);

        markup += `
            <line x1="${x1}" y1="${y1}" x2="${x2}" y2="${y2}"
                  stroke="#79b4da" stroke-opacity=".35" stroke-width="1"/>
        `;
        count++;
    }

    for (const a of accounts) {
        const [cx, cy] = positions.get(a.id);
        const color = a.score >= 70 ? "#ff69b4" : "#65e4e5";

        markup += `
            <circle cx="${cx}" cy="${cy}"
                    r="${a.score >= 70 ? 5 : 3}" fill="${color}">
                <title>${escapeHtml(a.displayName)} · ${a.score}</title>
            </circle>
        `;
    }

    return { markup, count };
}

function renderGraph() {
    let accounts = [...state.accounts]
        .sort((a, b) => b.score - a.score);

    if ($("#flagged-only").checked) {
        accounts = accounts.filter(a => a.score >= 70);
    }

    accounts = accounts.slice(0, 85);

    const graph = graphMarkup(accounts, 720, 400, 220);
    $("#graph").innerHTML = graph.markup;
    $("#graph-caption").textContent =
        accounts.length + " visible nodes · " +
        graph.count + " visible connections";
}

function render() {
    if (!account(actingId)) {
        actingId = state.accounts[0].id;
    }

    renderMetrics();
    renderSelectors();
    renderFeed();
    renderInsights();
    renderTables();
    renderGraph();

    const form = $("#simulation-form");
    for (const key of ["accounts", "botPercent", "seed"]) {
        form.elements[key].value = state.config[key];
    }
}

/* Navigation */

window.addEventListener("hashchange", showPage);
showPage();

/* Photo choices */

$("#photo-select").innerHTML = Object.entries(photoNames)
    .map(([key, value]) => `
        <option value="${key}">${escapeHtml(value[0])}</option>
    `).join("");

/* Search */

$("#search").addEventListener("input", () => {
    limit = 6;
    if (location.hash !== "#dashboard") location.hash = "#dashboard";
    if (state) renderFeed();
});

$("#more").addEventListener("click", () => {
    limit += 6;
    if (state) renderFeed();
});

/* Acting account */

$("#identity").addEventListener("change", event => {
    actingId = Number(event.target.value);
    renderSelectors();
    renderFeed();
});

/* Likes, comments and shares */

$("#feed").addEventListener("click", async event => {
    const button = event.target.closest("[data-action]");
    const post = event.target.closest(".post");
    if (!button || !post || !state) return;

    const postId = Number(post.dataset.id);
    const action = button.dataset.action;

    if (action === "like") {
        await change("/api/like", { actor: actingId, postId });
    }

    if (action === "comment") {
        const panel = post.querySelector(".comment-panel");
        panel.hidden = !panel.hidden;
        if (!panel.hidden) panel.querySelector("input").focus();
    }

    if (action === "share") {
        await change("/api/interact", {
            actor: actingId, postId, type: "share", text: ""
        });
    }
});

$("#feed").addEventListener("submit", async event => {
    if (!event.target.matches(".comment-form")) return;
    event.preventDefault();

    const post = event.target.closest(".post");
    const text = event.target.elements.text.value.trim();
    if (!text) return;

    await change("/api/interact", {
        actor: actingId,
        postId: post.dataset.id,
        type: "comment",
        text
    });
});

/* Create post */

$("#open-post").addEventListener("click", () => {
    if (!state) return;
    $("#post-author").value = actingId;
    $("#post-dialog").showModal();
});

$("#close-post").addEventListener("click", () => {
    $("#post-dialog").close();
});

$("#post-form").addEventListener("submit", async event => {
    event.preventDefault();

    const form = event.currentTarget;
    const data = new FormData(form);
    const file = data.get("upload");
    let photo = data.get("photo");

    try {
        if (file && file.size) {
            if (file.size > 2 * 1024 * 1024) {
                throw new Error("Image must be under 2 MB.");
            }

            const response = await fetch("/api/photo", {
                method: "POST",
                body: file
            });

            const result = await response.json();
            if (!response.ok) throw new Error(result.error || "Upload failed");
            photo = result.photo;
        }

        const ok = await change("/api/post", {
            author: data.get("author"),
            text: data.get("text").trim(),
            photo
        });

        if (ok) {
            $("#post-dialog").close();
            form.reset();
            $("#search").value = "";
            limit = 6;
            renderFeed();
        }
    } catch (error) {
        toast(error.message);
    }
});

/* Simulation */

$("#simulation-form").addEventListener("submit", async event => {
    event.preventDefault();
    if (!confirm("Replace the current simulation?")) return;

    const fields = Object.fromEntries(new FormData(event.currentTarget));
    await change("/api/simulate", fields);
});

/* Activity form */

$("#interaction-form").addEventListener("submit", async event => {
    event.preventDefault();
    const fields = Object.fromEntries(new FormData(event.currentTarget));
    await change("/api/interact", fields);
});

/* Graph traversal */

$("#flagged-only").addEventListener("change", () => {
    if (state) renderGraph();
});

$("#traversal-form").addEventListener("submit", async event => {
    event.preventDefault();

    try {
        const start = $("#traversal-start").value;
        const data = await api("/api/traversal?start=" + start);
        const names = ids => ids.map(id => account(id).displayName).join(", ");

        $("#traversal-result").textContent =
            "BFS: " + names(data.bfs) + " | DFS: " + names(data.dfs);
    } catch (error) {
        toast(error.message);
    }
});

/* Save and load */

$("#save").addEventListener("click", () => {
    change("/api/save", {});
});

$("#load").addEventListener("click", () => {
    if (confirm("Restore the saved snapshot?")) {
        change("/api/load", {});
    }
});

/* Start */

api("/api/state")
    .then(data => {
        state = data;
        render();
    })
    .catch(error => {
        toast("Start the C++ server first: " + error.message);
    });