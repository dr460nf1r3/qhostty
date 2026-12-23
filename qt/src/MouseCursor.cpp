#include "MouseCursor.h"

namespace qhostty {

Qt::CursorShape cursorShape(ghostty_action_mouse_shape_e shape) {
  switch (shape) {
    case GHOSTTY_MOUSE_SHAPE_HELP:
      return Qt::WhatsThisCursor;
    case GHOSTTY_MOUSE_SHAPE_POINTER:
    case GHOSTTY_MOUSE_SHAPE_ZOOM_IN:
    case GHOSTTY_MOUSE_SHAPE_ZOOM_OUT:
      return Qt::PointingHandCursor;
    case GHOSTTY_MOUSE_SHAPE_PROGRESS:
      return Qt::BusyCursor;
    case GHOSTTY_MOUSE_SHAPE_WAIT:
      return Qt::WaitCursor;
    case GHOSTTY_MOUSE_SHAPE_CELL:
    case GHOSTTY_MOUSE_SHAPE_CROSSHAIR:
      return Qt::CrossCursor;
    case GHOSTTY_MOUSE_SHAPE_TEXT:
    case GHOSTTY_MOUSE_SHAPE_VERTICAL_TEXT:
      return Qt::IBeamCursor;
    case GHOSTTY_MOUSE_SHAPE_ALIAS:
      return Qt::DragLinkCursor;
    case GHOSTTY_MOUSE_SHAPE_COPY:
      return Qt::DragCopyCursor;
    case GHOSTTY_MOUSE_SHAPE_MOVE:
    case GHOSTTY_MOUSE_SHAPE_ALL_SCROLL:
      return Qt::SizeAllCursor;
    case GHOSTTY_MOUSE_SHAPE_NOT_ALLOWED:
    case GHOSTTY_MOUSE_SHAPE_NO_DROP:
      return Qt::ForbiddenCursor;
    case GHOSTTY_MOUSE_SHAPE_GRAB:
      return Qt::OpenHandCursor;
    case GHOSTTY_MOUSE_SHAPE_GRABBING:
      return Qt::ClosedHandCursor;
    case GHOSTTY_MOUSE_SHAPE_E_RESIZE:
    case GHOSTTY_MOUSE_SHAPE_W_RESIZE:
    case GHOSTTY_MOUSE_SHAPE_EW_RESIZE:
    case GHOSTTY_MOUSE_SHAPE_COL_RESIZE:
      return Qt::SizeHorCursor;
    case GHOSTTY_MOUSE_SHAPE_N_RESIZE:
    case GHOSTTY_MOUSE_SHAPE_S_RESIZE:
    case GHOSTTY_MOUSE_SHAPE_NS_RESIZE:
    case GHOSTTY_MOUSE_SHAPE_ROW_RESIZE:
      return Qt::SizeVerCursor;
    case GHOSTTY_MOUSE_SHAPE_NE_RESIZE:
    case GHOSTTY_MOUSE_SHAPE_SW_RESIZE:
    case GHOSTTY_MOUSE_SHAPE_NESW_RESIZE:
      return Qt::SizeBDiagCursor;
    case GHOSTTY_MOUSE_SHAPE_NW_RESIZE:
    case GHOSTTY_MOUSE_SHAPE_SE_RESIZE:
    case GHOSTTY_MOUSE_SHAPE_NWSE_RESIZE:
      return Qt::SizeFDiagCursor;
    case GHOSTTY_MOUSE_SHAPE_DEFAULT:
    case GHOSTTY_MOUSE_SHAPE_CONTEXT_MENU:
    default:
      return Qt::ArrowCursor;
  }
}

}  // namespace qhostty
