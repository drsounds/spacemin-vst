import { chordsGuest } from "@/apps/chords/chordsGuest";
import type { Song } from "@/apps/chords/song";
import type { HumRuntime } from "@/apps/hum/HumRuntime";
import { loadSong } from "@/apps/hum/songStore";

/** Where apps/hum keeps the hummed song. plugin/bridge.js puts it in the project. */
export const SONG_STORAGE_KEY = "thereminen:hum-song:v1";

/** The hummed song of the project. The humming only reads it when the page opens. */
export class ProjectSong {
  private changed = false;

  /** A project was loaded: `saved` is its song, as it was stored. */
  load(saved: string | null) {
    if (saved === localStorage.getItem(SONG_STORAGE_KEY)) return;
    if (saved === null) localStorage.removeItem(SONG_STORAGE_KEY);
    else localStorage.setItem(SONG_STORAGE_KEY, saved);
    this.changed = true;
  }

  /** Whether there is another song since the last time this was asked. */
  take(): boolean {
    const { changed } = this;
    this.changed = false;
    return changed;
  }
}

/** Makes the humming take up the song of a project that is loaded while the page is open. */
export function followSong(runtime: typeof HumRuntime, project: ProjectSong): () => void {
  const { frame } = runtime.prototype;
  runtime.prototype.frame = function (context, settings) {
    if (project.take()) {
      (this as unknown as { song: Song | null }).song = loadSong();
      chordsGuest.song = null;
    }
    frame.call(this, context, settings);
  };
  return () => {
    runtime.prototype.frame = frame;
  };
}
