export interface LibraryTrack {
	id?: number;
	path: string;
	filename: string;
	extension: string;
	size: number;
	folder?: string;
	artist?: string;
	title?: string;
	album?: string;
	genre?: string;
	year?: number;
	isrc?: string;
	duration?: number;
	bitrate?: number;
	sample_rate?: number;
	channels?: number;
	bits?: number;
	codec?: string;
	lossless?: number;
	bpm?: number;
	musical_key?: string;
	camelot?: string;
	has_cover?: number;
	cover_path?: string;
	/** sha1.ext del file in <userData>/covers, servito come rx3-cover://covers/<cover_id> */
	cover_id?: string;
	added_at?: number;
	bpm_source?: "tag" | "analysis";
	key_source?: "tag" | "analysis";
	analysis_version?: number;
	quality_score?: number;
	quality_verdict?: string;
	quality_version?: number;
	favorite?: number;
	favorite_at?: number;
}

export interface DuplicateGroup {
	key: string;
	tracks: LibraryTrack[];
}

export interface LibraryStats {
	total: number;
	byExtension: Record<string, number>;
	totalSize: number;
	duplicates: number;
}
