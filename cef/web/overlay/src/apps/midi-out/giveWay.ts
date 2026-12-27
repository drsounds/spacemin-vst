import type { HandTracker } from "@/apps/hands/HandTracker";
import type { PoseTracker } from "@/apps/bodymin/PoseTracker";

/** While the body model loads, looking for hands rests this many times as long as it took. */
const REST = 2;

/**
 * Lets the body model load on a slow computer. Without a graphics card, finding the hands in one
 * picture can take most of a second. Done again in every frame it leaves the browser no time for
 * anything else, and the model never arrives. Meanwhile the hands stay where they were last seen.
 * Returns the undo.
 */
export function giveWayToLoading(
  hands: typeof HandTracker,
  poses: typeof PoseTracker,
  now = () => performance.now(),
): () => void {
  const { detect } = hands.prototype;
  const { create } = poses;
  let loading = 0;
  let restUntil = 0;
  const seen = new WeakMap<HandTracker, ReturnType<typeof detect>>();
  poses.create = async function () {
    loading++;
    try {
      return await create.call(poses);
    } finally {
      loading--;
    }
  };
  hands.prototype.detect = function (video) {
    const last = seen.get(this);
    const began = now();
    if (loading > 0 && last && began < restUntil) return last;
    const result = detect.call(this, video);
    const ended = now();
    restUntil = ended + (ended - began) * REST;
    seen.set(this, result);
    return result;
  };
  return () => {
    hands.prototype.detect = detect;
    poses.create = create;
  };
}
