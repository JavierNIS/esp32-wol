#pragma once

// Starts the HTTP server task, pinned to core 1.
// Must be called after the WireGuard tunnel is up.
void httpServerStart();
