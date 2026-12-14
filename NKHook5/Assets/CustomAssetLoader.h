#pragma once

namespace NKHook5::Assets
{
	/*
	 * Loads NKHook5's extension documents (and status definitions) out of the
	 * game's own asset archive (the jet file inside the game's Assets folder).
	 *
	 * This normally runs from the CBloonsTD5Game::LoadAssets patch. When that
	 * signature cannot be found (e.g. on an unsupported game build), it can
	 * safely be called earlier, from the game constructor patch instead.
	 *
	 * All game-function calls made here are guarded, so it is safe to call even
	 * when parts of the signature table failed to resolve.
	 */
	void LoadCustomAssetDocuments();
}
