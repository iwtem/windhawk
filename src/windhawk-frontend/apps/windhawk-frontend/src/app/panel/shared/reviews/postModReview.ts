import type { ReviewPostFields } from './modReviews';

export type ReviewPostReply = { id: number };

export async function postModReview(_fields: ReviewPostFields): Promise<ReviewPostReply> {
  throw new Error('Reviews are unavailable in the offline calendar build');
}
