"""
CYNEXIS — Intent Engine
Maps natural language to predefined actions. NO LLM dependency.
Uses keyword + pattern matching.
"""

import re
from typing import Optional
from core.constants import ActionName
from core.logger import get_logger

log = get_logger("intent")


# Intent mapping: pattern → ActionName
# Ordered by specificity (most specific first)
INTENT_PATTERNS: list[tuple[list[str], ActionName]] = [
    # Emergency
    (["emergency stop", "e stop", "panic stop"], ActionName.EMERGENCY_STOP),

    # Greetings
    (["say hello", "hello everyone", "greet everyone", "cynexis say hello"], ActionName.HELLO),
    (["introduce yourself", "who are you", "tell about yourself"], ActionName.INTRODUCE_SELF),
    (["wave hand", "wave your hand", "wave hello", "cynexis wave"], ActionName.WAVE),
    (["nod head", "nod your head"], ActionName.NOD),

    # Camera & Vision
    (["take a photo", "take photo", "take a picture", "take picture",
      "capture image", "capture photo"], ActionName.PHOTO),
    (["start recording", "start video", "begin recording"], ActionName.START_RECORDING),
    (["stop recording", "stop video", "end recording", "finish recording"], ActionName.STOP_RECORDING),
    (["what do you see", "what are you seeing", "describe what you see", "look around",
      "what's in front of you", "identify object", "describe scene", "what is in front of you"], ActionName.DESCRIBE_SCENE),

    # Movement
    (["stop", "halt", "freeze", "don't move", "do not move", "stand still"], ActionName.STOP),
    (["move forward", "go forward", "go ahead", "move ahead",
      "go straight"], ActionName.FORWARD),
    (["move backward", "go backward", "go back",
      "move back"], ActionName.BACKWARD),
    (["turn left", "go left", "move left"], ActionName.LEFT),
    (["turn right", "go right", "move right"], ActionName.RIGHT),

    # Gripper
    (["open the gripper", "open gripper", "grip open", "open hand",
      "open the hand", "open claw", "open the claw"], ActionName.GRIP_OPEN),
    (["close the gripper", "close gripper", "grip close", "close the hand",
      "close hand", "close claw", "close the claw"], ActionName.GRIP_CLOSE),

    # Arm
    (["raise arm", "raise the arm", "arm up", "lift arm", "lift the arm"], ActionName.ARM_UP),
    (["lower arm", "lower the arm", "arm down", "drop arm"], ActionName.ARM_DOWN),

    # Status (scoped to rover/robot/system to avoid laptop/other status questions)
    (["rover status", "robot status", "system status", "get status",
      "what's your status", "what is your status",
      "what is the rover status", "what is the robot status"], ActionName.GET_STATUS),
]


# Direct single-word direction commands (matched only when the entire utterance is the command)
_BARE_DIRECTION_COMMANDS: dict[str, ActionName] = {
    "forward": ActionName.FORWARD,
    "backward": ActionName.BACKWARD,
    "reverse": ActionName.BACKWARD,
    "left": ActionName.LEFT,
    "right": ActionName.RIGHT,
}

# Negation / prohibition guard for non-stop commands
_NEGATION_RE = re.compile(r"\b(do\s+not|don't|dont|never|shouldn't|should\s+not|won't|cannot|can't)\b")

# Conversational / explanatory prefixes that must never trigger hardware actions
_CONVERSATIONAL_QUESTION_RE = re.compile(
    r"^(how\s+(do|does|can|to|are)|why\s+|did\s+|does\s+|is\s+the\s+|has\s+the\s+|explain\b|what\s+is\s+(a|an|the)\b|what's\s+(a|an|the)\b|"
    r"what\s+is\s+left\b|what's\s+left\b|can\s+you\s+(explain|tell)\b|tell\s+me\s+(how|about|what)\b|"
    r"i\s+(like|love|want|need|prefer)\s+to\b|that'?s\s+right\b|"
    r"you\s+are\s+right\b|you'?re\s+right\b|all\s+right\b|more\s+forward\b|done\s+left\b)"
)

# Explicit robot-directed question/status patterns allowed past the conversational guard
_ALLOWED_ROBOT_QUESTIONS_RE = re.compile(
    r"\b(who\s+are\s+you|introduce\s+yourself|rover\s+status|robot\s+status|system\s+status|"
    r"your\s+status|what\s+do\s+you\s+see|what\s+are\s+you\s+seeing|in\s+front\s+of\s+you)\b"
)


class IntentEngine:
    """
    Maps natural language text to predefined ActionNames.
    Does NOT use an LLM — purely rule-based pattern matching.
    """

    def __init__(self):
        log.info(f"IntentEngine initialized with {len(INTENT_PATTERNS)} patterns")

    def classify(self, text: str) -> Optional[ActionName]:
        """
        Classify text into an action. Returns None if no match.

        Args:
            text: Natural language input (e.g., "move forward")

        Returns:
            ActionName or None
        """
        text_lower = text.lower().strip()
        if not text_lower:
            return None

        # Strip trailing punctuation for clean matching
        clean_lower = re.sub(r"[.!?,]+$", "", text_lower).strip()
        # Allow optional "cynexis" wake prefix for bare direction commands
        no_wake = re.sub(r"^cynexis[\s,]+", "", clean_lower).strip()

        # 1. Explicit STOP / EMERGENCY_STOP always take precedence (except negated "do not stop")
        if not _NEGATION_RE.search(no_wake):
            for patterns, action in INTENT_PATTERNS:
                if action in (ActionName.EMERGENCY_STOP, ActionName.STOP):
                    for pattern in patterns:
                        if re.search(r"\b" + re.escape(pattern) + r"\b", clean_lower):
                            log.info(f"Intent: '{text}' -> {action.value} (safety: '{pattern}')")
                            return action

        # 2. Negation guard: negated commands (e.g. "Do not move forward", "Don't turn right") -> CONVERSATION
        if _NEGATION_RE.search(no_wake):
            log.debug(f"Negation guard skipped action match for: '{text}'")
            return None

        # 3. Conversational / question guard (unless explicitly asking about rover status / vision / identity)
        if _CONVERSATIONAL_QUESTION_RE.search(no_wake) and not _ALLOWED_ROBOT_QUESTIONS_RE.search(no_wake):
            log.debug(f"Conversational guard skipped action match for: '{text}'")
            return None

        if no_wake in _BARE_DIRECTION_COMMANDS:
            action = _BARE_DIRECTION_COMMANDS[no_wake]
            log.info(f"Intent: '{text}' -> {action.value} (bare command: '{no_wake}')")
            return action

        for patterns, action in INTENT_PATTERNS:
            for pattern in patterns:
                # Use word boundaries to prevent substring collisions (e.g. "yes" in "yesterday")
                if re.search(r"\b" + re.escape(pattern) + r"\b", text_lower):
                    log.info(f"Intent: '{text}' -> {action.value} (matched: '{pattern}')")
                    return action

        log.debug(f"No intent match for: '{text}'")
        return None

    def is_robot_command(self, text: str) -> bool:
        """Check if text maps to a robot command (vs. a conversational query)."""
        return self.classify(text) is not None

    def get_all_patterns(self) -> dict[str, list[str]]:
        """Return all patterns for documentation/debugging."""
        return {
            action.value: patterns
            for patterns, action in INTENT_PATTERNS
        }


# Singleton
intent_engine = IntentEngine()
